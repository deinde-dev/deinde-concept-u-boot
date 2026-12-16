# SPDX-License-Identifier: GPL-2.0+
#
# Copyright 2025 Canonical Ltd.
# Written by Simon Glass <simon.glass@canonical.com>
#
# pylint: disable=too-many-lines
"""Control module for pickman - handles the main logic."""

from collections import namedtuple
from datetime import date, datetime
import fnmatch
import json
import os
import re
import signal
import sys
import tempfile
import time
import unittest

import requests  # pylint: disable=import-error

# Allow 'from pickman import xxx' to work via symlink
our_path = os.path.dirname(os.path.realpath(__file__))
sys.path.insert(0, os.path.join(our_path, '..'))

# pylint: disable=wrong-import-position,import-error
from pickman import agent
from pickman import database
from pickman import drift
from pickman import extern
from pickman import ftest
from pickman import gitlab_api
from pickman import splitcfg
from u_boot_pylib import claude
from u_boot_pylib import command
from u_boot_pylib import gitutil
from u_boot_pylib import terminal
from u_boot_pylib import tools
from u_boot_pylib import tout

# Default database filename
DB_FNAME = '.pickman.db'

# File asking a running 'poll' to stop or restart once its round is done
REQUEST_FNAME = '.pickman.request'

# Requests which 'stop' and 'restart' can make of a running 'poll'
POLL_REQUESTS = ('stop', 'restart')

# Seconds between checks for a request while 'poll' sleeps
REQUEST_CHECK = 5

# Status of a commit which is picked, but whose branch cannot be pushed or
# put in a merge request
UNPUSHED = 'unpushed'

# Statuses of the commits which are missing from the tree, so are parked
PARKED = ('conflict', UNPUSHED)

# Branch names to compare
BRANCH_MASTER = 'ci/master'
BRANCH_SOURCE = 'us/main'

# Git stat output parsing patterns
RE_GIT_STAT_SUMMARY = re.compile(
    r'(\d+)\s+files?\s+changed'
    r'(?:,\s*(\d+)\s+insertions?\([+]\))?'
    r'(?:,\s*(\d+)\s+deletions?\([-]\))?'
)
RE_GIT_STAT_FILE = re.compile(r'^([^|]+)\s*\|')

# Extract hash from line like "(cherry picked from commit abc123def)"
RE_CHERRY_PICK = re.compile(r'cherry picked from commit ([a-f0-9]+)')

# The line which 'git cherry-pick -x' adds, which nothing else should match
RE_PICK_LINE = re.compile(r'^\(cherry picked from commit ([0-9a-f]{40})\)$',
                          re.MULTILINE)

# Detect subtree merge commits on the first-parent chain
RE_SUBTREE_MERGE = re.compile(
    r"Subtree merge tag '([^']+)' of .* into (.*)")

# A release tag, e.g. 'v2027.01', or a release candidate, e.g. 'v2027.01-rc3'
RE_RELEASE_TAG = re.compile(r'^(v\d{4}\.\d{2})(-rc\d+)?$')

# Setting which holds the branch which 'poll --next' is picking from
POLL_SOURCE = 'poll-source'

# Header of each line of 'git blame --porcelain' output:
#   <40-char hash> <line in original file> <line in final file> [<num lines>]
RE_BLAME_LINE = re.compile(r'^([0-9a-f]{40}) \d+ (\d+)')

# Map from subtree path to update-subtree.sh name
SUBTREE_NAMES = {
    'dts/upstream': 'dts',
    'lib/mbedtls/external/mbedtls': 'mbedtls',
    'lib/lwip/lwip': 'lwip',
}

# Return codes for _subtree_run_update()
SUBTREE_OK = 0
SUBTREE_FAIL = 1
SUBTREE_CONFLICT = 2

# Named tuple for commit info
Commit = namedtuple('Commit', ['hash', 'chash', 'subject', 'date'])

# Named tuple for git stat output
# files: Number of files changed
# inserted: Number of lines inserted
# deleted: Number of lines deleted
# file_set: Set of modified file paths
GitStat = namedtuple('GitStat', ['files', 'inserted', 'deleted', 'file_set'])

# Named tuple for check results
# chash: Cherry-pick commit hash (full)
# orig_hash: Original commit hash that was cherry-picked
# subject: Commit subject line
# delta_ratio: Ratio of differences between original and cherry-pick
#   (0.0=identical, 1.0=completely different)
# orig_stats: Stats from original commit (files, insertions, deletions,
#   file_set)
# cherry_stats: Stats from cherry-pick commit
# reason: Reason for skipping analysis (None if analyzed)
CheckResult = namedtuple('CheckResult', [
    'chash', 'orig_hash', 'subject', 'delta_ratio',
    'orig_stats', 'cherry_stats', 'reason'
])

# Named tuple for commit with author
# hash: Full SHA-1 commit hash (40 characters)
# chash: Abbreviated commit hash (typically 7-8 characters)
# subject: First line of commit message (commit subject)
# author: Commit author name and email in format "Name <email>"
CommitInfo = namedtuple('CommitInfo',
                        ['hash', 'chash', 'subject', 'author'])

# Named tuple for simplified commit data passed to agent
# hash: Full SHA-1 commit hash (40 characters)
# chash: Abbreviated commit hash (typically 7-8 characters)
# subject: First line of commit message (commit subject)
# applied_as: Short hash if potentially already applied, None otherwise
AgentCommit = namedtuple('AgentCommit',
                         ['hash', 'chash', 'subject', 'applied_as'])

# Named tuple for get_next_commits() result
#
# commits: list of CommitInfo to cherry-pick
# merge_found: True if these commits came from a merge on the source branch
# advance_to: hash to advance the source position to, or None to stay put
# subtree_update: (name, tag) tuple if a subtree update is needed, else None
NextCommitsInfo = namedtuple('NextCommitsInfo',
                             ['commits', 'merge_found', 'advance_to',
                              'subtree_update'],
                             defaults=[None])

# Named tuple for prepare_apply() result
#
# commits: list of AgentCommit to cherry-pick
# branch_name: name of the branch to create for the MR
# original_branch: branch name before any conflict suffix
# merge_found: True if these commits came from a merge on the source branch
# advance_to: hash to advance the source position to, or None to stay put
ApplyInfo = namedtuple('ApplyInfo',
                       ['commits', 'branch_name', 'original_branch',
                        'merge_found', 'advance_to'])

# Named tuple for drift_collect() result
#
# base: upstream commit the downstream tree is compared against, being the
#     last commit cherry-picked from the source
# fdiffs: list of drift.FileDiff, one per file which differs from upstream
# verdicts: dict mapping path to the list of drift.Verdict for its hunks
# binary: list of paths which differ from upstream in binary content, and
#     which no downstream commit accounts for
# orphans: set of commits picked from a series which upstream never took, and
#     so treated as downstream-original rather than as cherry-picks
# touched: set of paths which a downstream-original commit has touched, so
#     that drift in them might have a justification
# skipped: number of files taken as wanted in full without being looked
#     inside, which a shallow run does for every file it would have blamed
# deleted: paths which a downstream commit has removed, so that blame cannot
#     say who did it and their hunks are taken as wanted
# subtree: paths inside a vendored subtree, which update-subtree.sh manages
#     rather than pickman, so they are no part of the drift figure
DriftInfo = namedtuple('DriftInfo',
                       ['base', 'fdiffs', 'verdicts', 'binary', 'orphans',
                        'touched', 'skipped', 'deleted', 'subtree'])


def parse_log_output(log_output, has_parents=False):
    """Parse git log output to extract CommitInfo tuples

    Args:
        log_output (str): Output from git log with format '%H|%h|%an|%s'
            or '%H|%h|%an|%s|%P' if has_parents is True
        has_parents (bool): If True, expects parents field at end and
            excludes it from subject parsing

    Returns:
        list: List of CommitInfo tuples
    """
    commits = []
    for line in log_output.split('\n'):
        if not line:
            continue
        parts = line.split('|')
        commit_hash = parts[0]
        chash = parts[1]
        author = parts[2]
        if has_parents:
            subject = '|'.join(parts[3:-1])
        else:
            subject = '|'.join(parts[3:])
        commits.append(CommitInfo(commit_hash, chash, subject, author))
    return commits


def run_git(args):
    """Run a git command and return output."""
    return command.output('git', *args).strip()


def compare_branches(master, source):
    """Compare two branches and return commit difference info.

    Args:
        master (str): Main branch to compare against
        source (str): Source branch to check for unique commits

    Returns:
        tuple: (count, Commit) where count is number of commits and Commit
            is the last common commit
    """
    # Find commits in source that are not in master
    count = int(run_git(['rev-list', '--count', f'{master}..{source}']))

    # Find the merge base (last common commit)
    base = run_git(['merge-base', master, source])

    # Get details about the merge-base commit
    info = run_git(['log', '-1', '--format=%H%n%h%n%s%n%ci', base])
    full_hash, chash, subject, commit_date = info.split('\n')

    return count, Commit(full_hash, chash, subject, commit_date)


def do_add_source(args, dbs):
    """Add a source branch to the database

    Finds the merge-base commit between master and source and stores it.

    Args:
        args (Namespace): Parsed arguments with 'source' attribute
        dbs (Database): Database instance

    Returns:
        int: 0 on success
    """
    source = args.source

    # Find the merge base commit
    base_hash = run_git(['merge-base', BRANCH_MASTER, source])

    # Get commit details for display
    info = run_git(['log', '-1', '--format=%h%n%s', base_hash])
    chash, subject = info.split('\n')

    # Store in database
    dbs.source_set(source, base_hash)
    dbs.commit()

    tout.info(f"Added source '{source}' with base commit:")
    tout.info(f'  Hash:    {chash}')
    tout.info(f'  Subject: {subject}')

    return 0


def do_list_sources(args, dbs):  # pylint: disable=unused-argument
    """List all tracked source branches

    Args:
        args (Namespace): Parsed arguments
        dbs (Database): Database instance

    Returns:
        int: 0 on success
    """
    sources = dbs.source_get_all()

    if not sources:
        tout.info('No source branches tracked')
    else:
        tout.info('Tracked source branches:')
        for name, last_commit in sources:
            tout.info(f'  {name}: {last_commit[:12]}')

    return 0


def do_compare(args, dbs):  # pylint: disable=unused-argument
    """Compare branches and print results.

    Args:
        args (Namespace): Parsed arguments
        dbs (Database): Database instance
    """
    count, base = compare_branches(BRANCH_MASTER, BRANCH_SOURCE)

    tout.info(f'Commits in {BRANCH_SOURCE} not in {BRANCH_MASTER}: {count}')
    tout.info('')
    tout.info('Last common commit:')
    tout.info(f'  Hash:    {base.chash}')
    tout.info(f'  Subject: {base.subject}')
    tout.info(f'  Date:    {base.date}')

    return 0


def parse_git_stat_output(stat_output):
    """Parse git show --stat output to extract file change statistics

    Args:
        stat_output (str): Output from 'git show --stat <hash>'

    Returns:
        GitStat: Named tuple with files, insertions, deletions, file_set
    """
    lines = stat_output.strip().split('\n')
    files_changed = 0
    insertions = 0
    deletions = 0
    changed_files = set()

    # Parse summary line: "5 files changed, 42 insertions(+), 13 deletions(-)"
    for line in lines:
        match = RE_GIT_STAT_SUMMARY.search(line)
        if match:
            files_changed = int(match.group(1))
            insertions = int(match.group(2)) if match.group(2) else 0
            deletions = int(match.group(3)) if match.group(3) else 0
            break

    # Parse individual file lines: "path/to/file.ext | 42 ++++----"
    for line in lines:
        match = RE_GIT_STAT_FILE.match(line)
        if match:
            filename = match.group(1).strip()
            if filename:
                changed_files.add(filename)

    return GitStat(files_changed, insertions, deletions, changed_files)


def calc_ratio(orig, cherry):
    """Get the ratio of differences between original and cherry-picked commits

    Args:
        orig (GitStat): Stats for original commit
        cherry (GitStat): Stats for cherry-pick commit

    Returns:
        float: Delta ratio (0.0 = identical, 1.0 = completely
            different)
    """
    # If both commits have no changes, they're identical
    if not (orig.inserted + orig.deleted) and not (cherry.inserted +
                                                    cherry.deleted):
        return 0.0

    # Calculate file set difference
    if orig.file_set or cherry.file_set:
        union = orig.file_set | cherry.file_set
        intersection = orig.file_set & cherry.file_set
        similarity = (len(intersection) / len(union) if union else 1.0)
    else:
        similarity = 1.0

    # Calculate line change difference
    orig_lines = orig.inserted + orig.deleted
    cherry_lines = cherry.inserted + cherry.deleted

    if not orig_lines and not cherry_lines:
        line_similarity = 1.0
    elif not orig_lines or not cherry_lines:
        line_similarity = 0.0
    else:
        line_ratio = (min(orig_lines, cherry_lines) /
                      max(orig_lines, cherry_lines))
        line_similarity = line_ratio

    # Overall similarity is the minimum of file and line similarity
    overall_similarity = min(similarity, line_similarity)

    # Delta ratio is 1 - similarity
    return 1.0 - overall_similarity


def get_orig_commit(cherry_commit_hash):
    """Find the original commit hash from a cherry-pick commit

    Args:
        cherry_commit_hash (str): Hash of the cherry-picked commit

    Returns:
        str: Original commit hash, or None if not found
    """
    try:
        # Get the commit message
        commit_msg = run_git(['log', '-1', '--format=%B', cherry_commit_hash])

        # Look for "(cherry picked from commit <hash>)" line
        for line in commit_msg.split('\n'):
            if 'cherry picked from commit' in line:
                match = RE_CHERRY_PICK.search(line)
                if match:
                    return match.group(1)

        return None
    except Exception:  # pylint: disable=broad-except
        return None


def check_commits(commits, min_lines):
    """Yield CheckResult entries for commits with delta analysis

    Args:
        commits (list): List of (commit_hash, chash, subject) tuples
        min_lines (int): Minimum lines changed to analyze

    Yields:
        CheckResult: Analysis result for each commit
    """
    for chash, _, subject in commits:
        # Skip merge commits
        is_merge = False
        try:
            parents = run_git(['log', '-1', '--format=%P', chash]).split()
            if len(parents) > 1:
                is_merge = True
        except Exception:  # pylint: disable=broad-except
            pass

        # Also check subject for merge indicators
        if not is_merge and (subject.startswith('Merge ') or
                             'Merge branch' in subject or
                             'Merge tag' in subject):
            is_merge = True

        if is_merge:
            yield CheckResult(
                chash, None, subject, 0.0,
                None, None, 'merge_commit'
            )
            continue

        # Find original commit
        orig_hash = get_orig_commit(chash)
        if not orig_hash:
            yield CheckResult(
                chash, None, subject, 0.0,
                None, None, 'not_cherry_pick'
            )
            continue

        # Get stats for both commits
        orig_stat = run_git(['show', '--stat', orig_hash])
        cherry_stat = run_git(['show', '--stat', chash])

        # Parse statistics
        orig_stats = parse_git_stat_output(orig_stat)
        cherry_stats = parse_git_stat_output(cherry_stat)

        # Skip small commits
        orig_total_lines = orig_stats.inserted + orig_stats.deleted
        cherry_total_lines = cherry_stats.inserted + cherry_stats.deleted
        max_lines = max(orig_total_lines, cherry_total_lines)

        if max_lines < min_lines:
            yield CheckResult(
                chash, orig_hash, subject, 0.0,
                orig_stats, cherry_stats, f'small_commit_{max_lines}_lines'
            )
            continue

        # Calculate delta ratio
        delta_ratio = calc_ratio(orig_stats, cherry_stats)

        yield CheckResult(
            chash, orig_hash, subject, delta_ratio,
            orig_stats, cherry_stats, None
        )


def check_verbose(result, threshold):
    """Print verbose output for a single check result

    Args:
        result (CheckResult): The check result to print
        threshold (float): Delta threshold for highlighting problems
    """
    chash_short = result.chash[:10]

    if result.reason:
        if result.reason == 'merge_commit':
            tout.info(f'{chash_short}: {result.subject}')
            tout.info('  → Skipped (merge commit)')
            tout.info('')
        elif result.reason == 'not_cherry_pick':
            tout.info(f'{chash_short}: {result.subject}')
            tout.info('  → Not a cherry-pick (no original commit found)')
            tout.info('')
        elif result.reason.startswith('small_commit'):
            lines = result.reason.split('_')[2]
            tout.info(f'{chash_short}: {result.subject}')
            tout.info(f'  → Skipped (only {lines} lines changed)')
            tout.info('')
        elif result.reason.startswith('error'):
            error = result.reason[6:]  # Remove 'error_' prefix
            tout.info(f'{chash_short}: {result.subject}')
            tout.info(f'  → Error checking delta: {error}')
            tout.info('')
    else:
        # Valid result with analysis
        tout.info(f'{chash_short}: {result.subject}')
        tout.info(f'  → Original: {result.orig_hash[:12]} '
                  f'({result.orig_stats.files} files, '
                  f'{result.orig_stats.inserted}+/'
                  f'{result.orig_stats.deleted}- lines)')
        tout.info(f'  → Cherry-pick: {result.cherry_stats.files} files, '
                  f'{result.cherry_stats.inserted}+/'
                  f'{result.cherry_stats.deleted}- lines')
        if result.delta_ratio > threshold:
            tout.info(f'  → Delta ratio: {result.delta_ratio:.1%} '
                      f'⚠️  LARGE DELTA!')
        else:
            tout.info(f'  → Delta ratio: {result.delta_ratio:.1%} ✓')
        tout.info('')


def print_check_header():
    """Print the standard header for check output table"""
    header = (f'{"Cherry-pick":<11} {"Delta%":>6} '
              f'{"Original":<10} Subject')
    dashes = f'{"-" * 11} {"-" * 6} {"-" * 10} -------'
    tout.info(header)
    tout.info(dashes)


def format_problem_commit(result, threshold):
    """Format a problematic commit in the standard table format

    Args:
        result (CheckResult): The check result to format
        threshold (float): Delta threshold for coloring

    Returns:
        str: Formatted commit line
    """
    delta_pct_val = result.delta_ratio * 100
    delta_pct = f'{delta_pct_val:.0f}'
    pct_field = f'{delta_pct:>6}'

    # Apply color
    col = terminal.Color()
    threshold_pct = threshold * 100
    if delta_pct_val >= 50:
        pct_field = col.build(terminal.Color.RED, pct_field)
    elif delta_pct_val >= threshold_pct:
        pct_field = col.build(terminal.Color.YELLOW, pct_field)

    return (f'{result.chash[:10]}  {pct_field} '
            f'{result.orig_hash[:10]} {result.subject}')


def get_branch_commits():
    """Get commits on current branch that differ from ci/master

    Returns:
        tuple: (current_branch, commits) where commits is a list of
            (full_hash, short_hash, subject) tuples
    """
    current_branch = run_git(['rev-parse', '--abbrev-ref', 'HEAD'])

    # Get all commits on current branch that aren't in ci/master
    commit_list = run_git(['log', '--reverse', '--format=%H|%h|%s',
                          f'{BRANCH_MASTER}..HEAD'])

    if not commit_list:
        return current_branch, []

    # Parse commit_list format: "full_hash|short_hash|subject" per line
    commits = []
    for line in commit_list.split('\n'):
        if line:
            parts = line.split('|', 2)
            commits.append((parts[0], parts[1], parts[2]))

    return current_branch, commits


def find_applied(commit, target_branch='ci/master'):
    """Find a commit on the target branch which may already apply a commit

    A commit picked with 'git cherry-pick -x' says which commit it comes
    from, so look for that first. Failing that, look for a commit with the
    same subject, which may be the same change applied some other way, so is
    only a hint for the agent to check.

    The subject must match exactly. A search for it in the commit messages
    finds longer subjects too, e.g. 'Prepare v2026.10' finds 'Prepare
    v2026.10-rc4', as well as pickman's commits recording the cherry-picks,
    which list the subjects in their bodies. The search is for a fixed
    string, since a subject can hold characters such as '+' or '(' which
    mean something else in a regular expression.

    Args:
        commit (CommitInfo): Commit to look for
        target_branch (str): Branch to look in

    Returns:
        str: Short hash of the commit found, or None if there is none
    """
    picked = run_git(['log', '--format=%h', '--fixed-strings', '-1',
                      f'--grep=(cherry picked from commit {commit.hash}',
                      target_branch])
    if picked:
        return picked.split()[0]
    found = run_git(['log', '--format=%h %s', '--fixed-strings',
                     f'--grep={commit.subject}', target_branch])
    for line in found.splitlines():
        chash, _, subject = line.partition(' ')
        if subject == commit.subject:
            return chash
    return None


def build_applied_map(commits, target_branch='ci/master'):
    """Find the commits which may already be applied to the target branch

    Args:
        commits (list of CommitInfo): Commits to check
        target_branch (str): Branch to look in

    Returns:
        dict: Maps the hash of each commit which may be applied to the short
            hash of the commit on the target branch which may apply it
    """
    applied_map = {}
    for commit in commits:
        try:
            applied = find_applied(commit, target_branch)
        except Exception:  # pylint: disable=broad-except
            # If the search fails, take the commit as not applied
            continue
        if applied:
            tout.info(f'{commit.chash} may already be applied as {applied}: '
                      f'{commit.subject}')
            applied_map[commit.hash] = applied
    if applied_map:
        tout.info(f'Found {len(applied_map)} potentially already applied'
                  ' commit(s)')
    return applied_map


def find_missing(commits, branch_name, applied_map, external_paths):
    """Find the commits of a set which are not on its branch

    The agent may stop part-way through a set, e.g. on a conflict it cannot
    resolve, and still report success. Recording the whole set as applied
    would then lose the rest of it, so look on the branch for the line which
    'git cherry-pick -x' adds for each commit.

    Some commits have no such line and need none: one which the agent may
    skip since it is already on the target, a savedefconfig resync which
    qconfig.py makes again, and one which only changes tools maintained as
    separate projects, which the agent drops.

    Args:
        commits (list of CommitInfo): Commits in the set
        branch_name (str): Branch holding the picks
        applied_map (dict): Commits which may already be on the target, from
            build_applied_map()
        external_paths (list of str): Paths of tools which are maintained as
            separate projects

    Returns:
        list of CommitInfo: Commits which are not on the branch, in order
    """
    log = run_git(['log', '--format=%B', f'{BRANCH_MASTER}..{branch_name}'])
    picked = set(RE_PICK_LINE.findall(log))
    missing = []
    for commit in commits:
        if (commit.hash in picked or commit.hash in applied_map or
                agent.is_qconfig_commit(commit.subject)):
            continue
        files = extern.changed_files(commit.hash) if external_paths else []
        if files and all(any(extern.is_under(fname, path)
                             for path in external_paths) for fname in files):
            continue
        missing.append(commit)
    return missing


def report_missing(branch_name, commits, missing):
    """Say which commits of a set are not on its branch

    Args:
        branch_name (str): Branch holding the picks
        commits (list of CommitInfo): Commits in the set
        missing (list of CommitInfo): Result from find_missing()
    """
    if not missing:
        return
    if len(missing) == len(commits):
        tout.warning(f'{branch_name}: none of the commits is on the branch')
        return
    tout.warning(f'{branch_name}: {len(missing)} of the {len(commits)} '
                 'commit(s) are not on the branch, so are parked:')
    for commit in missing[:5]:
        tout.warning(f'  {commit.chash} {commit.subject}')
    if len(missing) > 5:
        tout.warning(f'  ... and {len(missing) - 5} more')


def missing_note(missing):
    """Describe the commits of a set which are not on its branch

    Args:
        missing (list of CommitInfo): Result from find_missing()

    Return:
        str: Text to add to the merge request, or '' if none is missing
    """
    if not missing:
        return ''
    out = ['### Not picked', '',
           'These commits are not on the branch, so they are parked as '
           "conflicts, for 'pickman parked --retry' to take again:", '']
    out += [f'- `{commit.chash}` {commit.subject}' for commit in missing]
    return '\n'.join(out) + '\n\n'


def show_commit_diff(res, no_colour=False):
    """Show the difference between original and cherry-picked commit patches

    Args:
        res (CheckResult): Check result with commit hashes
        no_colour (bool): Disable colour output
    """
    tout.info(f'\n--- Patch diff between original {res.orig_hash[:8]} and '
              f'cherry-picked {res.chash[:8]} ---')

    # Get the patch content of each commit
    orig_patch = run_git(['show', '--no-ext-diff', res.orig_hash])
    cherry_patch = run_git(['show', '--no-ext-diff', res.chash])

    # Create temporary files and diff them
    with tempfile.NamedTemporaryFile(mode='w', suffix='_orig.patch',
                                     delete=False) as orig_file:
        orig_file.write(orig_patch)
        orig_path = orig_file.name

    with tempfile.NamedTemporaryFile(mode='w', suffix='_cherry.patch',
                                     delete=False) as cherry_file:
        cherry_file.write(cherry_patch)
        cherry_path = cherry_file.name

    try:
        # Diff the two patch files using system diff
        diff_args = ['diff', '-u']
        if not no_colour:
            diff_args.append('--color=always')
        diff_args.extend([orig_path, cherry_path])

        patch_diff = command.output(*diff_args, raise_on_error=False)
        if patch_diff:
            print(patch_diff)
        else:
            tout.info('(Patches are identical)')
    finally:
        # Clean up temporary files
        os.unlink(orig_path)
        os.unlink(cherry_path)

    tout.info('--- End patch diff ---\n')


def show_check_summary(bad, verbose, threshold, show_diff, no_colour):
    """Show summary of check results

    Args:
        bad (list): List of CheckResult objects with problems
        verbose (bool): Whether to show verbose output
        threshold (float): Delta threshold for problems
        show_diff (bool): Whether to show diffs for problems
        no_colour (bool): Whether to disable colour in diffs

    Returns:
        int: 0 if no problems, 1 if problems found
    """
    if bad:
        if verbose:
            tout.info(f'Found {len(bad)} commit(s) with large deltas:')
            tout.info('')
            print_check_header()
            for res in bad:
                tout.info(format_problem_commit(res, threshold))
                if show_diff:
                    show_commit_diff(res, no_colour)
        else:
            tout.info(f'{len(bad)} problem commit(s) found')
        return 1
    if verbose:
        tout.info('All cherry-picks have acceptable deltas ✓')
    return 0


def _read_tree_file(ref, path):
    """Read a file from a commit, or from the working tree

    Args:
        ref (str): Commit to read from, or None for the working tree
        path (str): Path of the file within the tree

    Returns:
        str: Contents of the file, or '' if it does not exist
    """
    if ref is None:
        if not os.path.exists(path):
            return ''
        return tools.read_file(path, binary=False)
    try:
        return command.output('git', 'show', f'{ref}:{path}',
                              capture_stderr=True)
    except command.CommandExc:
        return ''


def uses_split_config(ref):
    """Check whether a tree has a separate config for each phase

    Args:
        ref (str): Commit to check, or None for the working tree

    Returns:
        bool: True if the tree has a split config
    """
    kconfig_h = _read_tree_file(ref, splitcfg.KCONFIG_H)
    return bool(kconfig_h) and splitcfg.is_split(kconfig_h)


def _grep_kconfig(ref, regex):
    """Find the lines in the Kconfig files which match a regex

    Args:
        ref (str): Commit to look in, or None for the working tree
        regex (str): Extended regex

    Returns:
        str: Matching lines, or '' if there are none
    """
    grep_args = ['grep', '-h', '-E', regex] + ([ref] if ref else [])
    try:
        return command.output('git', *grep_args, '--', '*Kconfig*')
    except command.CommandExc:
        return ''


def split_scan(base, head):
    """Find constructs which need adapting for a split config

    The renamed options come from the base, so that a commit which adds an
    option with the old name, e.g. a board's 'config TEXT_BASE', does not
    hide its own use of it.

    Args:
        base (str): Commit to compare from
        head (str): Commit to compare to, or None for the working tree

    Returns:
        tuple: (found, need) where found is a list of splitcfg.Finding and
            need is a list of options which need 'phases ppl'
    """
    diff_args = ['diff', '-U0', base] + ([head] if head else [])
    renamed = splitcfg.get_renamed(_grep_kconfig(base, splitcfg.KCONFIG_DEF))
    found = splitcfg.find(splitcfg.parse_added(run_git(diff_args)), renamed)
    prefixes = splitcfg.get_prefixes(
        _read_tree_file(head, splitcfg.XPL_PHASES))
    kconfig = _grep_kconfig(head, splitcfg.kconfig_regex(prefixes))
    variants = splitcfg.get_variants(kconfig, prefixes)
    phased = splitcfg.get_phased(_grep_kconfig(head, splitcfg.KCONFIG_DEF))
    return found, splitcfg.needs_phases(found, variants, phased, prefixes)


def _kconfig_files(option):
    """Find the Kconfig files in the working tree which define an option

    Args:
        option (str): Option name, without CONFIG_

    Returns:
        list of str: Paths of the files, empty if there are none
    """
    try:
        out = command.output('git', 'grep', '-l', '-E',
                             rf'^\s*(menu)?config\s+{option}\s*$', '--',
                             '*Kconfig*')
    except command.CommandExc:
        return []
    return out.splitlines()


def split_fix(found, need):
    """Adapt the working tree for a split config

    Args:
        found (list of splitcfg.Finding): Constructs found
        need (list of str): Options which need 'phases ppl'

    Returns:
        tuple:
            list of str: Files which were changed
            list of str: Options which were given 'phases ppl'
    """
    changed = []
    for path in sorted({item.path for item in found}):
        if not os.path.exists(path):
            continue
        where = {}
        for item in found:
            if item.path == path and item.kind == splitcfg.RENAMED:
                where.setdefault(item.line, set()).add(item.option)
        old = tools.read_file(path, binary=False)
        new = splitcfg.convert(path, old, where)
        if new != old:
            tools.write_file(path, new, binary=False)
            changed.append(path)
    added = []
    for option in need:
        for path in _kconfig_files(option):
            old = tools.read_file(path, binary=False)
            new = splitcfg.add_phases(old, option)
            if new != old:
                tools.write_file(path, new, binary=False)
                if path not in changed:
                    changed.append(path)
                if option not in added:
                    added.append(option)
    return changed, added


def split_fix_note(found, changed, added):
    """Describe how split_fix() adapts a commit, for its commit message

    Args:
        found (list of splitcfg.Finding): Constructs found
        changed (list of str): Files which split_fix() changed
        added (list of str): Options which split_fix() gave 'phases ppl'

    Returns:
        str: Note line, starting '[pickman]'
    """
    parts = []
    if any(item.kind != splitcfg.RENAMED and item.path in changed
           for item in found):
        parts.append('convert to per-phase config macros')
    names = sorted({item.option for item in found
                    if item.kind == splitcfg.RENAMED and item.path in changed})
    if names:
        parts.append('use ' + ', '.join(splitcfg.PPL_PREFIX + name
                                        for name in names))
    if added:
        parts.append(f"add 'phases ppl' to {', '.join(added)}")
    return f"[pickman] {'; '.join(parts)}"


def split_amend():
    """Adapt the commit at HEAD for a split config

    This does what the agent is asked to do after each cherry-pick, for
    picks which have no agent. Anything which cannot be converted is left
    for split_note() to report.

    Returns:
        str: Note added to the end of the commit message, or '' if nothing
            needs changing
    """
    found, need = split_scan('HEAD~1', 'HEAD')
    changed, added = split_fix(found, need) if found or need else ([], [])
    missing = [option for option in need if option not in added]
    if missing:
        tout.warning("No Kconfig entry to add 'phases ppl' to: "
                     f"{' '.join(missing)}")
    if not changed:
        return ''
    note = split_fix_note(found, changed, added)
    msg = run_git(['log', '-1', '--format=%B'])
    run_git(['add', '--'] + changed)

    # The commit may now change nothing, if the tree already does what it
    # intends, so keep it, empty, as a record of the pick
    run_git(['commit', '-q', '--amend', '--allow-empty', '-m',
             f'{msg}\n\n{note}'])
    return note


def split_note(base, head):
    """Check picked commits against a split config, for the MR description

    Args:
        base (str): Commit to compare from, e.g. ci/master
        head (str): Branch with the picked commits

    Returns:
        str: Note describing anything which still needs adapting, or '' if
            there is nothing to report or the target has no split config
    """
    if not uses_split_config(base):
        return ''
    found, need = split_scan(base, head)
    lines = splitcfg.format_report(found, need)
    if not lines:
        return ''
    tout.warning('These picked commits still need adapting for the split '
                 'config:')
    for line in lines:
        tout.warning(f'  {line}')
    body = '\n'.join(f'- {line}' for line in lines)
    return f'### Split config\nStill needs adapting:\n{body}\n'


def do_split_check(args, dbs):  # pylint: disable=unused-argument
    """Check commits for constructs which need adapting for a split config

    Args:
        args (Namespace): Parsed arguments with 'range' and 'fix'
        dbs (Database): Database instance

    Returns:
        int: 0 if nothing needs adapting, 1 otherwise
    """
    base, _, head = args.range.partition('..')
    head = head or 'HEAD'
    if not uses_split_config(head):
        tout.info('The tree does not have a split config')
        return 0
    found, need = split_scan(base, head)
    if args.fix and (found or need):
        if head != 'HEAD':
            tout.error('-f needs a range ending at HEAD')
            return 1
        changed, added = split_fix(found, need)
        if changed:
            tout.info(f"Adapted for the split config: {' '.join(changed)}")
            tout.info(f'note: {split_fix_note(found, changed, added)}')

        # Once the macros are converted, the scan no longer finds an option
        # which could not be given 'phases ppl', so keep reporting it
        missing = [option for option in need if option not in added]
        found, need = split_scan(base, None)
        need = sorted(set(need) | set(missing))
    lines = splitcfg.format_report(found, need)
    for line in lines:
        tout.warning(line)
    return 1 if lines else 0


def do_check(args, dbs):  # pylint: disable=unused-argument
    """Check current branch for cherry-picks with large deltas

    Args:
        args (Namespace): Parsed arguments with 'threshold', 'min_lines',
            'verbose', and 'diff' attributes
        dbs (Database): Database instance

    Returns:
        int: 0 on success, 1 on failure
    """
    threshold = args.threshold
    min_lines = args.min_lines
    verbose = args.verbose
    show_diff = args.diff

    current_branch, commits = get_branch_commits()

    if verbose:
        tout.info(f'Checking branch: {current_branch}')
        tout.info(f'Delta threshold: {threshold:.1%}')
        tout.info(f'Minimum lines to check: {min_lines}')
        tout.info(f'Found {len(commits)} commits to check')
        tout.info('')

    bad = []
    header_printed = False

    # Process commits using the generator
    for res in check_commits(commits, min_lines):
        is_problem = not res.reason and res.delta_ratio > threshold

        if verbose:
            check_verbose(res, threshold)
        elif is_problem:
            # Non-verbose: only show problems on one line
            if not header_printed:
                print_check_header()
                header_printed = True
            tout.info(format_problem_commit(res, threshold))

        if is_problem:
            bad.append(res)
            if show_diff:
                show_commit_diff(res, args.no_colour)

    return show_check_summary(bad, verbose, threshold, show_diff,
                              args.no_colour)


def do_check_gitlab(args, dbs):  # pylint: disable=unused-argument
    """Check GitLab permissions for the configured token

    Args:
        args (Namespace): Parsed arguments with 'remote' attribute
        dbs (Database): Database instance (unused)

    Returns:
        int: 0 on success with sufficient permissions, 1 otherwise
    """
    remote = args.remote

    perms = gitlab_api.check_permissions(remote)
    if not perms:
        return 1

    tout.info(f"GitLab permission check for remote '{remote}':")
    tout.info(f"  Host:         {perms.host}")
    tout.info(f"  Project:      {perms.project}")
    tout.info(f"  User:         {perms.user}")
    tout.info(f"  Access level: {perms.access_name}")
    tout.info('')
    tout.info('Permissions:')
    tout.info(f"  Push branches:    {'Yes' if perms.can_push else 'No'}")
    tout.info(f"  Create MRs:       {'Yes' if perms.can_create_mr else 'No'}")
    tout.info(f"  Merge MRs:        {'Yes' if perms.can_merge else 'No'}")

    if not perms.can_create_mr:
        tout.warning('')
        tout.warning('Insufficient permissions to create merge requests!')
        tout.warning('The user needs at least Developer access level.')
        return 1

    tout.info('')
    tout.info('All required permissions are available.')
    return 0


def do_check_external(args, dbs):  # pylint: disable=unused-argument
    """Check that pickman can send changes to each external project

    Args:
        args (Namespace): Parsed arguments (unused)
        dbs (Database): Database instance (unused)

    Returns:
        int: 0 if pull requests can be opened in every project, 1 otherwise
    """
    try:
        projects = extern.get_projects()
    except ValueError as exc:
        tout.error(str(exc))
        return 1
    bad = False
    configured = {proj.path for proj in projects}
    for name, path in sorted(extern.MOVED_OUT.items()):
        if path not in configured:
            tout.error(f'{name}: No [external:{name}] section in '
                       f'{gitlab_api.CONFIG_FILE}')
            bad = True
    if not projects:
        return 1 if bad else 0

    gh_problem = extern.check_gh()
    if gh_problem:
        tout.error(gh_problem)
        bad = True
    for proj in projects:
        problems = extern.check_project(proj, not gh_problem)
        for problem in problems:
            tout.error(f'{proj.name}: {problem}')
        if problems:
            bad = True
        elif not gh_problem:
            tout.info(f'{proj.name}: OK, using {proj.repo} and '
                      f'{proj.remote}/{proj.branch}')
    return 1 if bad else 0


def drift_read_accepts():
    """Read the accept file, which records intentional deltas from upstream

    Return:
        list of drift.Accept: Entries, empty if there is no accept file
    """
    if not os.path.exists(drift.ACCEPT_FILE):
        return []
    return drift.read_accepts(tools.read_file(drift.ACCEPT_FILE, binary=False))


def drift_write_accepts(accepts):
    """Write the accept file

    Args:
        accepts (list of drift.Accept): Entries to write
    """
    tools.write_file(drift.ACCEPT_FILE, drift.format_accepts(accepts),
                     binary=False)


def drift_cherry_picks(rng, sources):
    """Sort the cherry-picks in a range into genuine ones and orphans

    A commit which records '(cherry picked from commit X)' has only really
    come from upstream if X is reachable from a tracked source.  Some
    downstream commits are picked from a series which upstream never took, so
    X exists in no source; their change is downstream-only work which upstream
    does not have.  Treating those as cherry-picks would report the work as
    drift and offer to revert it, so they are separated out here.

    Args:
        rng (str): Commit range to examine, e.g. 'base..branch'
        sources (list of str): Tracked source refs to resolve against

    Return:
        tuple:
            set of str: Hashes of the genuine cherry-picks
            set of str: Hashes of the orphans, picked from an unmerged series
    """
    reachable = set()
    for ref in sources:
        if gitutil.ref_exists(ref):
            reachable.update(gitutil.rev_list(ref))

    # A trailer may abbreviate the hash, so index the reachable commits by
    # each prefix length which turns up
    by_len = {}

    genuine = set()
    orphan = set()
    for chash, body in gitutil.log_bodies(rng, no_merges=True):
        found = RE_CHERRY_PICK.findall(body)
        if not found:
            continue
        ref = found[-1]
        if len(ref) >= 40:
            known = ref in reachable
        else:
            prefixes = by_len.get(len(ref))
            if prefixes is None:
                prefixes = {full[:len(ref)] for full in reachable}
                by_len[len(ref)] = prefixes
            known = ref in prefixes
        if known:
            genuine.add(chash)
        else:
            orphan.add(chash)
    return genuine, orphan


def drift_downstream_commits(source, branch, sources=None):
    """Find the commits made downstream which did not come from upstream

    Commits added since the trees diverged which carry no cherry-pick line are
    downstream-original: they are the reason the trees are allowed to differ.
    Merges are ignored, since their content belongs to the commits they merge.

    A commit picked from a series which upstream never took counts as
    downstream-original too, since upstream has no such change to match.

    Args:
        source (str): Source branch name, e.g. 'us/master'
        branch (str): Downstream branch to examine, e.g. 'ci/master'
        sources (list of str): Tracked source refs to resolve cherry-picks
            against, or None to use just the source being compared

    Return:
        tuple:
            set of str: Hashes of the downstream-original commits
            set of str: Paths which those commits touch
            set of str: Hashes of the orphans, picked from an unmerged series
    """
    fork = gitutil.merge_base(branch, source)
    rng = f'{fork}..{branch}'
    genuine, orphan = drift_cherry_picks(rng, sources or [source])

    hashes = set()
    paths = set()
    for chash, files in gitutil.log_commits_with_files(rng, no_merges=True):
        if chash not in genuine:
            hashes.add(chash)
            paths.update(files)
    return hashes, paths, orphan


def drift_renames(rng):
    """List the files renamed in a range of commits, oldest first

    Args:
        rng (str): Commit range, e.g. 'fork..branch'

    Return:
        list of tuple: (old path, new path) for each rename
    """
    out = command.output('git', 'log', '--reverse', '--no-merges', '-M',
                         '--name-status', '--diff-filter=R', '--format=',
                         rng, raise_on_error=False)
    renames = []
    for line in out.splitlines():
        parts = line.split('\t')
        if len(parts) == 3 and parts[0].startswith('R'):
            renames.append((parts[1], parts[2]))
    return renames


def drift_follow_renames(paths, renames):
    """Carry the paths downstream commits touched through later renames

    When upstream renames a directory, the pick of that rename carries any
    downstream work on the files to their new paths, but the downstream
    commits only ever named the old ones. Without following the rename,
    that work looks like drift.

    Args:
        paths (set of str): Paths which downstream commits touched
        renames (list of tuple): (old, new) pairs, oldest first

    Return:
        dict: Maps each new path reached this way to its original path
    """
    moved = {}
    for old, new in renames:
        if old in moved:
            moved[new] = moved[old]
        elif old in paths:
            moved[new] = old
    return moved


def drift_lines_added(rng, path, down_hashes):
    """Collect the lines downstream-original commits added to a file

    Args:
        rng (str): Commit range, e.g. 'fork..branch'
        path (str): File, as the commits named it
        down_hashes (set of str): Hashes of the downstream-original commits

    Return:
        set of str: The added lines, stripped
    """
    out = command.output('git', 'log', '--no-merges', '-p',
                         '--format=commit %H', rng, '--', path,
                         raise_on_error=False)
    lines = set()
    keep = False
    for line in out.splitlines():
        if line.startswith('commit '):
            keep = line.split()[1] in down_hashes
        elif keep and line.startswith('+') and not line.startswith('+++'):
            lines.add(line[1:].strip())
    return lines


def drift_blame(branch, path, down_hashes):
    """Find which downstream lines of a file a downstream commit wrote

    Args:
        branch (str): Downstream branch to blame
        path (str): File to blame
        down_hashes (set of str): Hashes of the downstream-original commits

    Return:
        dict: Maps line number to the hash of the downstream-original commit
            which last touched it; lines left by a cherry-pick are absent
    """
    out = gitutil.blame(branch, path)
    blame = {}
    for line in out.splitlines():
        match = RE_BLAME_LINE.match(line)
        if match and match.group(1) in down_hashes:
            blame[int(match.group(2))] = match.group(1)
    return blame


def source_position(dbs, source):
    """Find how far upstream a source is brought in

    A source's commits can arrive through another source: upstream merges
    next into main at each release, so pickman brings next's commits in
    through main while next's own position stays where it is. Measured from
    that position, next looks thousands of commits behind. So go on to where
    the source meets each other source's position, if that is further.

    Args:
        dbs (Database): Database instance
        source (str): Source branch name, e.g. 'us/next'

    Return:
        tuple: (commit, via), where commit is the position to measure from
            and via is the source it is reached through, or None for the
            source's own position; or (None, None) if the source is unknown
    """
    pos = dbs.source_get(source)
    if not pos:
        return None, None
    via = None
    for name, other in dbs.source_get_all():
        if name == source or not other:
            continue
        try:
            meet = gitutil.merge_base(other, source)
        except command.CommandExc:
            continue
        if meet and meet != pos and gitutil.is_ancestor(pos, meet):
            pos, via = meet, name
    return pos, via


def drift_renamed(branch):
    """Get the options which a branch's split config renames

    Args:
        branch (str): Downstream branch to examine

    Return:
        set of str: Old names of the renamed options, or None if the branch
            does not have a split config
    """
    if not uses_split_config(branch):
        return None
    return splitcfg.get_renamed(_grep_kconfig(branch, splitcfg.KCONFIG_DEF))


# pylint: disable-next=too-many-locals,too-many-branches
def drift_collect(dbs, source, branch, deep=False, base=None):
    """Compare the downstream tree with upstream and classify every delta

    Args:
        dbs (Database): Database instance
        source (str): Source branch name, e.g. 'us/master'
        branch (str): Downstream branch to examine, e.g. 'ci/master'
        deep (bool): Blame the files which downstream commits touch, to find
            drift inside them; otherwise assume such files are wholly intended
        base (str): Upstream commit to compare against, overriding the tracked
            source position; None to use the position from source_position().
            An override lets drift be computed for a past point, since it
            makes the result a pure function of (branch, base)

    Return:
        DriftInfo: Result of the comparison, or None if the source is unknown
    """
    if base is None:
        base, _ = source_position(dbs, source)
        if not base:
            tout.error(f"Source '{source}' not found - use "
                       "'pickman add-source'")
            return None

    accepts = drift_read_accepts()
    # Resolve cherry-picks against every tracked source, so that a commit
    # picked from a series which upstream never took is not mistaken for one
    # whose change upstream already has
    tracked = [name for name, _ in dbs.source_get_all()] or [source]
    down_hashes, down_paths, orphans = drift_downstream_commits(
        source, branch, tracked)
    rng = f'{gitutil.merge_base(branch, source)}..{branch}'
    moved = drift_follow_renames(down_paths, drift_renames(rng))
    down_paths = down_paths | set(moved)

    diff = gitutil.diff(base, branch)
    fdiffs = drift.parse_diff(diff)

    # pickman converts each commit it picks into a tree with a split config,
    # so such a difference from upstream is not drift
    renamed = drift_renamed(branch)

    if deep:
        to_blame = sum(1 for fd in fdiffs if fd.path in down_paths
                       and not fd.binary and not fd.deleted)
        if to_blame:
            tout.info(f'Blaming {to_blame} file(s) touched downstream '
                      '(this may take a while)...')

    verdicts = {}
    binary = []
    deleted = []
    subtree = []
    skipped = 0
    subtree_paths = tuple(SUBTREE_NAMES)
    for fdiff in fdiffs:
        # A vendored subtree is managed by update-subtree.sh, not by picks.
        # Its contents differ from upstream because they track a different
        # project, so calling that drift would offer to revert work which is
        # not pickman's, and calling it absent would advise a cherry-pick
        # which could not bring it.  Note that provenance alone cannot tell:
        # a subtree squash commit carries no cherry-pick line, so it reads as
        # downstream-original and its files as wanted - which means the same
        # file can look wanted or drifted depending only on how recently the
        # subtree was pulled.  Hence the explicit test here
        if fdiff.path.startswith(subtree_paths):
            subtree.append(fdiff.path)
            continue
        touched = fdiff.path in down_paths
        if fdiff.binary:
            if not touched and not drift.match_accept(accepts, fdiff.path,
                                                      drift.ALL_HUNKS):
                binary.append(fdiff.path)
            continue
        blame = None
        if touched:
            # A file which is gone downstream cannot be blamed, and a shallow
            # run does not try to tell one hunk from another.  Either way the
            # downstream commits get the benefit of the doubt, but the two are
            # worth counting apart: only one of them can be acted on
            if fdiff.deleted or not deep:
                verdicts[fdiff.path] = [
                    drift.Verdict(hunk, drift.WANTED, 'downstream file')
                    for hunk in fdiff.hunks]
                if fdiff.deleted:
                    deleted.append(fdiff.path)
                else:
                    skipped += 1
                continue
            blame = drift_blame(branch, fdiff.path, down_hashes)
        verdicts[fdiff.path] = drift.classify(fdiff, accepts, blame,
                                              renamed)
        if fdiff.path in moved:
            drift_credit_moved(verdicts, fdiff.path, moved[fdiff.path], rng,
                               down_hashes)

    return DriftInfo(base, fdiffs, verdicts, binary, orphans, down_paths,
                     skipped, deleted, subtree)


def drift_credit_moved(verdicts, path, old, rng, down_hashes):
    """Credit downstream work done before a rename

    Blame credits the lines of a renamed file to the pick of the rename, so a
    hunk whose lines a downstream commit added under the old path still reads
    as drift. Mark those as wanted.

    Args:
        verdicts (dict): Maps path to its list of Verdict, updated here
        path (str): File, at its new path
        old (str): The path downstream commits knew it by
        rng (str): Commit range, e.g. 'fork..branch'
        down_hashes (set of str): Hashes of the downstream-original commits
    """
    if not any(vdt.state == drift.DRIFT for vdt in verdicts[path]):
        return
    added = drift_lines_added(rng, old, down_hashes)
    verdicts[path] = [
        drift.Verdict(vdt.hunk, drift.WANTED, f'downstream, as {old}')
        if vdt.state == drift.DRIFT and drift.lines_from(vdt.hunk, added)
        else vdt for vdt in verdicts[path]]


def drift_absent_paths(info):
    """List the files which upstream has and this tree never received

    Args:
        info (DriftInfo): Result from drift_collect()

    Return:
        list of tuple: (path, number of lines the file has), largest first
    """
    out = []
    for path, verdicts in info.verdicts.items():
        hunks = [vdt.hunk for vdt in verdicts if vdt.state == drift.ABSENT]
        if hunks:
            lines = sum(1 for hunk in hunks for line in hunk.lines[1:]
                        if line[:1] in '+-')
            out.append((path, lines))
    return sorted(out, key=lambda item: (-item[1], item[0]))


def drift_paths(info):
    """List the files which have drift, worst first

    Args:
        info (DriftInfo): Result from drift_collect()

    Return:
        list of tuple: (path, number of drift hunks), most drift first
    """
    out = []
    for path, verdicts in info.verdicts.items():
        count = sum(1 for vdt in verdicts if vdt.state == drift.DRIFT)
        if count:
            out.append((path, count))
    out += [(path, 0) for path in info.binary]
    return sorted(out, key=lambda item: (-item[1], item[0]))


def drift_state_counts(info):
    """Count the hunks in each classification across all files

    Args:
        info (DriftInfo): Result from drift_collect()

    Return:
        dict: Maps state (WANTED, ACCEPTED, DRIFT) to the number of hunks
    """
    states = {drift.WANTED: 0, drift.ACCEPTED: 0, drift.REORDER: 0,
              drift.SPLIT: 0, drift.ABSENT: 0, drift.DRIFT: 0}
    for verdicts in info.verdicts.values():
        for vdt in verdicts:
            states[vdt.state] += 1
    return states


def drift_percent(states):
    """Work out what fraction of the divergence from upstream is drift

    This measures how much of what makes the downstream branch differ from
    upstream is spurious rather than intended: the drift hunks as a share of
    every hunk which differs.  Binary files are not counted, since they have
    no hunks.

    Args:
        states (dict): Hunk counts by state from drift_state_counts()

    Return:
        float: Drift as a percentage of all differing hunks, 0.0 if there are
            no hunks at all
    """
    total = sum(states.values())
    if not total:
        return 0.0
    return 100.0 * states[drift.DRIFT] / total


# Build used to check that a revert leaves a tree which still compiles.  It
# writes out of tree, so it does not dirty the working copy it is checking
DEFAULT_BUILD_CMD = 'um build sandbox'

# How many lines of a failed build to show; the first errors name the symbol
BUILD_ERROR_LINES = 8

# Builds boards which compile the reverted files, from the tree being fixed
BUILDMAN = './tools/buildman/buildman'

# Where those builds go; each board keeps its own directory, so that the
# next revert in the same area builds incrementally
BOARDS_DIR = os.path.join(tempfile.gettempdir(), 'pickman-drift-boards')

# buildman's exit code when a board built with warnings but no errors
BUILDMAN_WARNINGS = 101

# Most boards to build for one area, beyond sandbox
DEFAULT_MAX_BOARDS = 4

# Architectures whose boards are chosen first, other things being equal,
# since their toolchains are the ones most often installed
PREFERRED_ARCHS = ('arm', 'riscv', 'x86')

# Says which boards build some lines in the tree being fixed; this is the
# copy beside pickman, since the tree may be too old to have the command
CODMAN = os.path.join(os.path.dirname(os.path.realpath(__file__)), '..',
                      'codman', 'codman.py')


def drift_build_cmd(args):
    """Work out the build command which checks a revert

    Args:
        args (Namespace): Parsed arguments, read for 'build_cmd' and
            'no_build'

    Return:
        str: Command to run, or None if building is turned off
    """
    if getattr(args, 'no_build', False):
        return None
    return (getattr(args, 'build_cmd', None) or
            gitlab_api.get_config_value('build', 'command') or
            DEFAULT_BUILD_CMD)


def drift_build_ok(build_cmd):
    """Run a check against the reverted working tree

    The identifier check cannot see a short name like a three-letter struct
    member, so building is the only answer to 'does this revert leave
    something which compiles'.  It runs against the reverted working tree,
    before anything is committed.

    A command which passes says only that this check passed.  It does not say
    the revert is right: a downstream test may depend on the very bytes being
    reverted, which compiles perfectly and fails when run.  The command is
    whatever is configured, so it can build and test both - the exit status is
    all that is looked at.

    Args:
        build_cmd (str): Command to run

    Return:
        tuple:
            bool: True if the build succeeded
            str: The tail of the output when it did not, else ''
    """
    tout.info(f'  building with: {build_cmd}')
    # Run through a shell, so that a command may chain with && or | as the
    # documentation says it can.  Splitting it into words instead would hand
    # '&&' to the first program as an argument, which fails in a way that
    # looks like the revert being at fault
    res = command.run_one('sh', '-c', build_cmd, capture=True,
                          capture_stderr=True, raise_on_error=False)
    if not res.return_code:
        return True, ''
    out = (res.combined or res.stderr or res.stdout or '')
    lines = [line for line in out.splitlines() if line.strip()]
    return False, chr(10).join(lines[:BUILD_ERROR_LINES])


def drift_codman_boards(info, paths):
    """Ask codman which boards build the lines each revert touches

    Args:
        info (DriftInfo): Result from drift_collect()
        paths (list of str): Files being reverted

    Return:
        tuple:
            dict: Maps each path to the set of boards which build its drift
            set of str: Boards of a commonly used architecture
    """
    specs = []
    for path in paths:
        lines = []
        for vdt in info.verdicts.get(path, []):
            if vdt.state == drift.DRIFT:
                hunk = vdt.hunk
                lines += range(hunk.start, hunk.start + max(hunk.count, 1))
        ranges = drift.line_ranges(lines)
        specs += [f'{path}:{first}-{last}' for first, last in ranges] or [path]
    candidates = {path: set() for path in paths}
    preferred = set()
    if not specs or not os.path.exists(CODMAN):
        return candidates, preferred
    res = command.run_one(CODMAN, 'boards', '--format', 'json', *specs,
                          capture=True, capture_stderr=True,
                          raise_on_error=False)
    try:
        found = json.loads(res.stdout or '[]')
    except ValueError:
        tout.warning(f'codman could not say which boards build these files: '
                     f'{(res.stderr or "").strip()[:200]}')
        return candidates, preferred
    for entry in found:
        for board, detail in entry['boards'].items():
            candidates.setdefault(entry['path'], set()).add(board)
            if detail['arch'] in PREFERRED_ARCHS:
                preferred.add(board)
    return candidates, preferred


def drift_choose_boards(info, paths, limit):
    """Choose boards to build, beyond sandbox, which compile some files

    Sandbox builds very little driver or arch code, so a revert can pass
    the build check and still break the board it was written for. codman
    says which boards build the lines each revert touches, so a hunk inside
    an '#ifdef' is checked on a board which has it on.

    Args:
        info (DriftInfo): Result from drift_collect()
        paths (list of str): Files being reverted
        limit (int): Most boards to choose

    Return:
        tuple:
            list of str: Boards to build
            list of str: Files which no board was found for, sandbox aside
    """
    found, preferred = drift_codman_boards(info, paths)
    # Sandbox is built anyway by the build check
    candidates = {path: boards for path, boards in found.items()
                  if not any(board.startswith('sandbox') for board in boards)}
    return drift.pick_boards(candidates, limit, preferred)


def drift_build_boards(boards):
    """Build some boards from the working tree with buildman

    Args:
        boards (list of str): Boards to build

    Return:
        dict: Maps each board which failed to the tail of its errors
    """
    failed = {}
    for board in boards:
        tout.info(f'  building {board} with buildman')
        # --boards matches the name exactly; a bare name is a pattern, and
        # one which matches more boards (e.g. a '-optee' variant) is refused
        # with -w, so would look like a failed build
        res = command.run_one(BUILDMAN, '-w', '-o',
                              os.path.join(BOARDS_DIR, board), '--boards',
                              board, capture=True, capture_stderr=True,
                              raise_on_error=False)
        # buildman exits with 100 for errors and 101 for warnings alone,
        # which a missing binary blob counts as
        if res.return_code not in (0, BUILDMAN_WARNINGS):
            out = (res.stdout or '') + (res.stderr or '')
            errors = [line for line in out.splitlines()
                      if 'error' in line.lower()] or out.splitlines()
            failed[board] = chr(10).join(errors[:BUILD_ERROR_LINES])
    return failed


def drift_check_boards(boards, paths):
    """Check that a reverted working tree still builds some boards

    A board which fails is built again without the revert, so that a board
    which was already broken, or has no toolchain here, is not held against
    the revert.

    Args:
        boards (list of str): Boards to build
        paths (list of str): Files being reverted, to name in a failure

    Return:
        tuple:
            dict: Maps each board the revert breaks to the tail of its errors
            list of str: Reverted files which those errors name
    """
    failed = drift_build_boards(boards)
    if not failed:
        return {}, []
    run_git(['stash'])
    try:
        before = drift_build_boards(list(failed))
    finally:
        run_git(['stash', 'pop'])
    for board in sorted(before):
        tout.warning(f'  {board} fails without the revert too, so it says '
                     'nothing about it')
        del failed[board]
    text = chr(10).join(failed.values())
    culprits = [path for path in paths if f'{path}:' in text]
    return failed, culprits


# Names searched for in one go, to keep the command line sane
GREP_BATCH = 200

# How many declined files to name before summarising the rest
DECLINE_SHOWN = 5

# Files which describe rather than build, so nothing in them can break
DOC_SUFFIXES = ('.rst', '.txt', '.md', '.yaml', '.yml', '.json')


def drift_grep_names(names, branch):
    """Find every line in a branch which uses any of some names

    One search covers the whole area, since a search for each name in turn
    means thousands of git processes and takes minutes on a large one.

    Args:
        names (list of str): Names to look for, matched as whole words
        branch (str): Branch to search

    Return:
        list of tuple: (path, line number, text) for each matching line
    """
    hits = []
    names = sorted(names)
    for pos in range(0, len(names), GREP_BATCH):
        cmd = ['git', 'grep', '-n', '-w']
        for name in names[pos:pos + GREP_BATCH]:
            cmd += ['-e', name]
        cmd.append(branch)
        out = command.output(*cmd, raise_on_error=False)
        for line in out.splitlines():
            # 'git grep <rev>' prints 'rev:path:lineno:text'
            parts = line.split(':', 3)
            if len(parts) == 4 and parts[2].isdigit():
                hits.append((parts[1], int(parts[2]), parts[3]))
    return hits


# pylint: disable-next=too-many-locals,too-many-branches
def drift_load_bearing(info, paths, branch):
    """Find files whose revert would remove something still in use

    Reverting a hunk takes out the lines it adds.  Where those lines define
    something and other code still refers to it, the revert leaves the tree
    unable to build.  Nothing else catches this: the tree builds before, so
    the first sign of trouble is CI failing on a merge request already open.

    A use which the revert itself removes does not count, since it goes away
    with the definition.  That is judged line by line rather than by file: a
    file being reverted for one hunk may still use the name somewhere the
    revert does not touch, and taking the whole file as safe would miss it.

    Args:
        info (DriftInfo): Result from drift_collect()
        paths (list of str): Files about to be reverted
        branch (str): Branch to search for remaining users

    Return:
        dict: Maps path to a list of (name, file still using it, what the
            revert does to it), for the files which cannot safely be reverted
    """
    # The history file records every run, so it mentions names which nothing
    # uses; searching it would decline almost everything
    ignore = {HISTORY_FILE, drift.ACCEPT_FILE}

    names_for = {}
    dropped = {}
    hunks_for = {}
    for path in paths:
        hunks = [vdt.hunk for vdt in info.verdicts.get(path, [])
                 if vdt.state == drift.DRIFT]
        hunks_for[path] = hunks
        names = drift.removed_identifiers(hunks)
        if names:
            names_for[path] = names
        # Lines this revert takes away, so a use on one of them goes too
        dropped[path] = {num for hunk in hunks for num in hunk.added}

    every = set()
    for names in names_for.values():
        every.update(names)
    if not every:
        return {}

    hits = drift_grep_names(every, branch)

    held = {}
    for path, names in names_for.items():
        for name in sorted(names):
            for user, num, text in hits:
                if user == path or user in ignore:
                    continue
                # Cheap test first: the regex below is far more costly and
                # most lines in the batch matched some other name
                if name not in text:
                    continue
                if user.endswith(DOC_SUFFIXES):
                    # Documentation cannot fail to build
                    continue
                # A line which defines the name itself is not a user of
                # ours: every linker script declares its own __rel_dyn_end,
                # and two device trees may label unrelated nodes alike
                if name in drift.defined_names(text, user):
                    continue
                # A name inside a string or a comment is not a dependency:
                # reverting a definition cannot break a line which only
                # mentions the word
                if not drift.is_code_reference(text, name):
                    continue
                # A use which is itself being reverted disappears with the
                # definition, so it does not hold anything back
                if user in dropped and num in dropped[user]:
                    continue
                # Say which hazard it is: a name on both sides of the hunk
                # is not taken away, it goes back to an older form, and the
                # callers of the newer one are what break
                verb = ('changes' if drift.survives_revert(hunks_for[path],
                                                           name)
                        else 'removes')
                held.setdefault(path, []).append((name, user, verb))
                break
            if path in held:
                break
    return held


def drift_callers(ref, name, path):
    """Find the C files at a ref which call a function, other than one file

    Args:
        ref (str): Commit or branch to search
        name (str): Function name
        path (str): File to leave out, the one defining it

    Return:
        list of str: Files with a line calling the function
    """
    out = command.output('git', 'grep', '-n', '-w', name, ref, '--', '*.c',
                         raise_on_error=False)
    # Only a call counts: a variable or parameter of the same name, or a
    # mention in a comment, says nothing about whether the hook is used
    call = re.compile(rf'\b{re.escape(name)}\s*\(')
    files = []
    for line in out.splitlines():
        parts = line.split(':', 3)
        if len(parts) < 4 or parts[1] == path:
            continue
        text = parts[3].strip()
        if text.startswith(('/*', '*', '//')) or not call.search(text):
            continue
        if name in drift.defined_names(parts[3], parts[1]):
            continue
        if parts[1] not in files:
            files.append(parts[1])
    return files


def drift_dead_hooks(info, paths, branch):
    """Find reverts which would add a function nothing here calls

    Upstream may call a hook from common code which this tree has replaced,
    e.g. by an event. Reverting a board to upstream's version then defines
    the hook, which builds perfectly, but nothing calls it, so whatever it
    did silently stops.

    Args:
        info (DriftInfo): Result from drift_collect()
        paths (list of str): Files to be reverted
        branch (str): Downstream branch

    Return:
        dict: Maps each path to decline to a list of (function, a file
            upstream calls it from)
    """
    dead = {}
    for path in paths:
        hunks = [vdt.hunk for vdt in info.verdicts.get(path, [])
                 if vdt.state == drift.DRIFT]
        for name in sorted(drift.restored_functions(hunks)):
            upstream = drift_callers(info.base, name, path)
            if upstream and not drift_callers(branch, name, path):
                dead.setdefault(path, []).append((name, upstream[0]))
    return dead


def drift_select(bad, info, patterns=None, unambiguous=False):
    """Narrow a list of drifted files down to those asked for

    Args:
        bad (list of tuple): (path, hunk count) from drift_paths()
        info (DriftInfo): Result from drift_collect()
        patterns (list of str): Globs a path must match, or None for any
        unambiguous (bool): True to keep only files which no downstream
            commit has touched, whose drift therefore cannot be justified

    Return:
        list of tuple: The entries which are wanted, in the order given
    """
    out = []
    for path, count in bad:
        if unambiguous and path in info.touched:
            continue
        if patterns and not any(fnmatch.fnmatch(path, pat) or
                                path.startswith(pat.rstrip('*'))
                                for pat in patterns):
            continue
        out.append((path, count))
    return out


def drift_show_orphans(info):
    """List the commits picked from a series no tracked source has

    Upstream may take such a series later, at which point the commit becomes
    an ordinary cherry-pick and its delta should match upstream again, so
    these are worth looking at again as upstream moves.

    Args:
        info (DriftInfo): Result from drift_collect()
    """
    tout.info(f'{len(info.orphans)} commit(s) picked from a series no '
              'tracked source has:')
    for line in gitutil.commit_summaries(sorted(info.orphans)):
        tout.info(f'  {line}')


def drift_show_fingerprints(info):
    """List each drift hunk with the fingerprint which identifies it

    The fingerprint is what 'drift-accept -u' takes, so without this there is
    no way to accept a single hunk rather than a whole file.

    Args:
        info (DriftInfo): Result from drift_collect()
    """
    for path, _ in drift_paths(info):
        hunks = [vdt.hunk for vdt in info.verdicts.get(path, [])
                 if vdt.state == drift.DRIFT]
        if not hunks:
            continue
        tout.info(path)
        for hunk in hunks:
            plus = sum(1 for line in hunk.lines[1:] if line.startswith('+'))
            minus = sum(1 for line in hunk.lines[1:] if line.startswith('-'))
            tout.info(f'  {hunk.fingerprint}  {hunk.lines[0][:46]:<46} '
                      f'+{plus} -{minus}')


def drift_show_same(states):
    """Show how many hunks say the same as upstream, in different words

    Args:
        states (dict): Hunk counts by state from drift_state_counts()
    """
    for state, what in ((drift.REORDER, 'only reorder lines'),
                        (drift.SPLIT,
                         'only adapt upstream to the split config')):
        if states[state]:
            tout.info(f'  {states[state]} hunk(s) {what}, so they say the '
                      'same as upstream')


def drift_show_report(info, show_list, show_diff):
    """Show what the comparison with upstream found

    Args:
        info (DriftInfo): Result from drift_collect()
        show_list (bool): List each file which has drift
        show_diff (bool): Show the drift hunks themselves

    Return:
        int: 0 if the tree has no drift, 1 if it has
    """
    states = drift_state_counts(info)

    bad = drift_paths(info)
    total = len(info.fdiffs)
    tout.info(f'Comparing with upstream {info.base[:12]}')
    tout.info(f'  {total} file(s) differ from upstream')
    tout.info(f'  {states[drift.WANTED]} hunk(s) wanted, explained by '
              'downstream commits')
    tout.info(f'  {states[drift.ACCEPTED]} hunk(s) accepted by '
              f'{drift.ACCEPT_FILE}')
    drift_show_same(states)
    if info.orphans:
        tout.info(f'  {len(info.orphans)} commit(s) picked from a series no '
                  "tracked source has, treated as downstream ('-o' to list)")
    absent = drift_absent_paths(info)
    if absent:
        lines = sum(count for _, count in absent)
        tout.info(f'  {len(absent)} file(s) upstream has which this tree '
                  f'never received ({lines} lines), reported apart from '
                  "drift ('drift-fix --missing')")
    tout.info(f'  {states[drift.DRIFT]} hunk(s) of drift in {len(bad)} '
              f'file(s), {drift_percent(states):.0f}% of divergence')

    # Drift in a file no downstream commit has touched cannot have a
    # justification, so say how much of the total is certain
    sure = drift_select(bad, info, None, True)
    if sure and len(sure) != len(bad):
        hunks = sum(count for _, count in sure)
        tout.info(f'    of which {hunks} hunk(s) in {len(sure)} file(s) are '
                  "in files no downstream commit has touched ('drift-fix -u')")

    if info.skipped:
        tout.info(f'  {info.skipped} file(s) which downstream commits touch '
                  'were taken as wanted without being looked inside; drop '
                  "'-s' to blame them")
    if info.subtree:
        tout.info(f'  {len(info.subtree)} file(s) are in a vendored subtree; '
                  'update-subtree.sh owns these, but they still differ from '
                  'upstream and must survive each pull')
    if info.deleted:
        tout.info(f'  {len(info.deleted)} file(s) deleted downstream cannot '
                  "be blamed, so their hunks are taken as wanted ('-l' to "
                  'list)')

    if not bad:
        tout.info('')
        tout.info('No drift from upstream ✓')
        return 0

    if show_list:
        tout.info('')
        for path, count in bad:
            what = f'{count} hunk(s)' if count else 'binary'
            tout.info(f'  {what:>12}  {path}')
        for path in sorted(info.deleted):
            tout.info(f'  {"deleted":>12}  {path}')

    if show_diff:
        # Print the patch plainly, so that it can be piped to 'git apply -R'
        print(drift.build_patch(info.fdiffs, info.verdicts), end='')

    tout.info('')
    tout.info("Run 'pickman drift-fix' to revert these to upstream, or "
              "'pickman drift-accept' to record one as intentional")
    return 1


def resolve_compare(args):
    """Work out the downstream branch and upstream base for a comparison

    Applies the --upstream override, which is read-only and does not touch the
    database.  It lets drift be computed against a chosen upstream commit - for
    example a reconstructed historical position - rather than the tracked one.

    Args:
        args (Namespace): Parsed arguments, read for 'branch' and 'upstream'

    Return:
        tuple:
            str: Downstream branch to examine
            str: Upstream commit to compare against, or None to use the
                tracked source position

    Raises:
        ValueError: If an upstream commit is given which does not resolve
    """
    base = getattr(args, 'upstream', None)
    if base and not gitutil.ref_exists(f'{base}^{{commit}}'):
        raise ValueError(f"Upstream commit '{base}' not found")
    return args.branch, base


def do_drift(args, dbs):
    """Report deltas from upstream which no downstream commit accounts for

    Args:
        args (Namespace): Parsed arguments with 'source', 'branch', 'shallow',
            'list', 'diff', 'fingerprints', 'orphans' and 'upstream'
        dbs (Database): Database instance

    Return:
        int: 0 if the tree has no drift, 1 if it has or on error
    """
    try:
        branch, base = resolve_compare(args)
    except ValueError as exc:
        tout.error(str(exc))
        return 1
    info = drift_collect(dbs, args.source, branch, not args.shallow, base=base)
    if not info:
        return 1
    ret = drift_show_report(info, args.list, args.diff)
    if args.fingerprints:
        tout.info('')
        drift_show_fingerprints(info)
    if getattr(args, 'orphans', False) and info.orphans:
        tout.info('')
        drift_show_orphans(info)
    return ret


def drift_accept_paths(args):
    """Work out which paths a drift-accept call covers

    Args:
        args (Namespace): Parsed arguments, read for 'path' and 'from_file'

    Return:
        list of str: Paths to accept, in the order given

    Raises:
        ValueError: If neither or both of the two are given, or the file
            names nothing
    """
    from_file = getattr(args, 'from_file', None)
    if bool(args.path) == bool(from_file):
        raise ValueError("Give either a path or --from, not both")
    if not from_file:
        return [args.path]

    if from_file == '-':
        text = sys.stdin.read()
    else:
        text = tools.read_file(from_file, binary=False)
    paths = [line.strip() for line in text.splitlines()
             if line.strip() and not line.startswith('#')]
    if not paths:
        raise ValueError(f"No paths found in '{from_file}'")
    return paths


def do_drift_accept(args, dbs):  # pylint: disable=unused-argument
    """Record one or more deltas from upstream as intentional

    Args:
        args (Namespace): Parsed arguments with 'path', 'from_file', 'hunk',
            'message' and 'dry_run'
        dbs (Database): Database instance (unused)

    Return:
        int: 0 on success, 1 on failure
    """
    try:
        paths = drift_accept_paths(args)
    except (ValueError, IOError) as exc:
        tout.error(str(exc))
        return 1

    accepts = drift_read_accepts()
    have = {(ent.pattern, ent.fingerprint) for ent in accepts}

    added = []
    for path in paths:
        new = drift.Accept(path, args.hunk, args.message)
        if (new.pattern, new.fingerprint) in have:
            # With a list, an entry already recorded is not worth failing over
            if len(paths) == 1:
                tout.error(f"'{path}' is already accepted")
                return 1
            tout.info(f"  {path}: already accepted, skipped")
            continue
        have.add((new.pattern, new.fingerprint))
        added.append(new)

    what = ('every hunk' if args.hunk == drift.ALL_HUNKS
            else f'hunk {args.hunk}')
    if getattr(args, 'dry_run', False):
        tout.info(f'Would accept {what} in {len(added)} path(s):')
        for ent in added:
            tout.info(f'  {ent.pattern}')
        return 0

    if not added:
        tout.info('Nothing to accept')
        return 0

    drift_write_accepts(accepts + added)
    if len(added) == 1:
        tout.info(f"Accepted {what} in '{added[0].pattern}': "
                  f'{added[0].reason}')
    else:
        tout.info(f'Accepted {what} in {len(added)} path(s): '
                  f'{args.message}')
    tout.info(f'Updated {drift.ACCEPT_FILE} - commit this to record it')
    return 0


# Where the knowledge of which commit adds a file came from
ORIGIN_RECORDED = 'recorded'
ORIGIN_INFERRED = 'inferred'


def drift_absent_origin(dbs, source_id, source, paths):
    """Find the commit which adds each file this tree never received

    A parked conflict in the database is a record: pickman tried that commit
    and set it aside, so its files are missing for a known reason.  Where
    there is no such record the log is searched instead, which gives a good
    starting point but is a guess - the file may have gone missing during a
    pick which pickman believed had succeeded.

    Args:
        dbs (Database): Database instance
        source_id (int): Source branch id
        source (str): Source branch to search when nothing is recorded
        paths (list of str): Files which are absent downstream

    Return:
        dict: Maps path to (hash, subject, where it came from)
    """
    want = set(paths)
    found = {}

    # A parked commit is a record of why the file is missing
    for _, chash, subj in status_parked(dbs, source_id):
        if not gitutil.ref_exists(f'{chash}^{{commit}}'):
            continue
        for _, files in gitutil.log_commits_with_files(f'{chash}^!'):
            for path in files:
                if path in want and path not in found:
                    found[path] = (chash, subj, ORIGIN_RECORDED)

    # Anything left has to be looked up, which is a guess rather than a record
    for path in paths:
        if path in found:
            continue
        out = command.output('git', 'log', '--diff-filter=A', '-1',
                             '--format=%H%x00%s', source, '--', path,
                             raise_on_error=False).strip()
        if '\x00' in out:
            chash, subj = out.split('\x00', 1)
            found[path] = (chash, subj, ORIGIN_INFERRED)
    return found


def drift_absent_partial(origin, absent):
    """Find files whose restore would apply only part of a commit

    A file which arrives without the rest of its commit is half a change: the
    Makefile entry which builds it, or the devicetree which includes it, may
    still be missing.  Cherry-picking the commit brings the whole thing, so
    that is what should happen instead.

    Args:
        origin (dict): Result from drift_absent_origin()
        absent (set of str): Every file which is absent downstream

    Return:
        dict: Maps path to (hash, subject, where from, other files still
            absent, files the commit also changes)
    """
    partial = {}
    for path, (chash, subj, where) in origin.items():
        others = set()
        changed = set()
        for status, name in gitutil.commit_file_status(chash):
            if name == path:
                continue
            if status == 'A':
                if name in absent:
                    others.add(name)
            else:
                # A file the commit changes rather than adds is present here,
                # but its hunks came with the commit and are missing too
                changed.add(name)
        if others or changed:
            partial[path] = (chash, subj, where, sorted(others),
                             sorted(changed))
    return partial


def drift_absent_reason(dbs, source_id, paths):
    """Find parked commits which add the files a restore would bring back

    An absent file is often not cruft at all: the commit which adds it was
    parked as a conflict and never retried.  Saying so explains the change far
    better than guessing at a mangled conflict resolution.

    Args:
        dbs (Database): Database instance
        source_id (int): Source branch id
        paths (list of str): Files which are absent downstream

    Return:
        dict: Maps path to the (hash, subject) parked commit which adds it
    """
    parked = status_parked(dbs, source_id)
    if not parked:
        return {}
    want = set(paths)
    found = {}
    for _, chash, subj in parked:
        if not gitutil.ref_exists(f'{chash}^{{commit}}'):
            continue
        for _, files in gitutil.log_commits_with_files(f'{chash}^!'):
            for path in files:
                if path in want:
                    found.setdefault(path, (chash, subj))
    return found


def drift_cited(source, branch):
    """Collect the upstream commits which downstream cherry-picks name

    Args:
        source (str): Source branch name, e.g. 'us/main'
        branch (str): Downstream branch, e.g. 'ci/master'

    Return:
        set of str: Hashes from '(cherry picked from commit ...)' lines, as
            written, so possibly abbreviated
    """
    fork = gitutil.merge_base(branch, source)
    cited = set()
    for _, body in gitutil.log_bodies(f'{fork}..{branch}', no_merges=True):
        cited.update(RE_CHERRY_PICK.findall(body))
    return cited


def drift_arrived(chash, branch, cited):
    """Check whether an upstream commit has reached the downstream branch

    Args:
        chash (str): Full hash of the upstream commit
        branch (str): Downstream branch
        cited (set of str): Result from drift_cited()

    Return:
        bool: True if the branch has the commit, merged or cherry-picked
    """
    if chash in cited or any(len(ref) < 40 and chash.startswith(ref)
                             for ref in cited):
        return True
    return gitutil.is_ancestor(chash, branch)


def drift_remover(hunk, path, rng):
    """Find the upstream commit which removed the lines a hunk adds

    Blame says who wrote a line, not who deleted one, so a hunk which only
    adds lines downstream - lines upstream has since dropped - has nothing
    to blame.  Searching upstream for the longest of those lines finds the
    commit which took it away.

    Args:
        hunk (Hunk): Hunk to examine
        path (str): File the hunk is in
        rng (str): Upstream range to search, e.g. 'fork..base'

    Return:
        str: Hash of the commit, or None if upstream never had the lines
    """
    lines = [line[1:].strip() for line in hunk.lines[1:]
             if line.startswith('+')]
    lines = [line for line in lines if len(line) >= drift.SIGNIFICANT_LEN]
    if not lines:
        return None
    # A change and its revert can sit on a branch whose net effect is nil,
    # which history simplification would hide; that is just the case here
    out = command.output('git', 'log', '--full-history', '--format=%H', '-S',
                         max(lines, key=len), rng, '--', path,
                         raise_on_error=False)
    found = out.split()
    return found[0] if found else None


def drift_origins(info, paths, rng):
    """Find the upstream commits behind the hunks a revert puts back

    Args:
        info (DriftInfo): Result from drift_collect()
        paths (list of str): Files to be reverted
        rng (str): Upstream range to search for removals, e.g. 'fork..base'

    Return:
        dict: Maps path to the set of upstream hashes behind its drift
    """
    origins = {}
    for path in paths:
        lines = []
        hashes = set()
        for vdt in info.verdicts.get(path, []):
            if vdt.state != drift.DRIFT:
                continue
            ups = drift.upstream_lines(vdt.hunk)
            if ups:
                lines += ups
            else:
                chash = drift_remover(vdt.hunk, path, rng)
                if chash:
                    hashes.add(chash)
        if lines:
            try:
                out = gitutil.blame(info.base, path,
                                    ranges=drift.line_ranges(lines))
                hashes.update(match.group(1) for match in
                              map(RE_BLAME_LINE.match, out.splitlines())
                              if match)
            except command.CommandExc:
                pass
        if hashes:
            origins[path] = hashes
    return origins


def drift_missing_parts(chash, paths, branch):
    """Find the files where an upstream commit's change is still missing

    Args:
        chash (str): Upstream commit
        paths (set of str): Files the revert covers, which are left out
        branch (str): Downstream branch

    Return:
        list of str: Other files the commit changes whose change is not on
            the downstream branch
    """
    missing = []
    for status, name in gitutil.commit_file_status(chash):
        if name in paths or status == 'D':
            continue
        patch = command.output('git', 'show', '--format=', chash, '--', name,
                               binary=True).decode('utf-8',
                                                   errors='surrogateescape')
        res = command.run_one('git', 'show', f'{branch}:{name}', capture=True,
                              capture_stderr=True, raise_on_error=False,
                              binary=True)
        text = (res.stdout.decode('utf-8', errors='surrogateescape')
                if not res.return_code else None)
        if not drift.change_present(patch, text):
            missing.append(name)
    return missing


def drift_partial(info, paths, source, branch):
    """Find files whose revert would apply only part of an upstream commit

    Drift is not always a mangled conflict resolution.  Sometimes an upstream
    commit never arrived at all, and the half of it in a file which is
    otherwise in step shows up as drift.  Reverting that half alone brings in
    code which uses a struct member or function from the other half, which
    does not build - or, worse, builds on sandbox and breaks a board.
    Picking the commit brings the whole change instead.

    Args:
        info (DriftInfo): Result from drift_collect()
        paths (list of str): Files to be reverted
        source (str): Source branch name, e.g. 'us/main'
        branch (str): Downstream branch, e.g. 'ci/master'

    Return:
        tuple:
            dict: Maps each path to decline to a list of (hash, subject,
                other files still missing) for the commits it would split
            dict: Maps the hash of each commit the revert brings in whole,
                which never arrived here, to its subject
    """
    origins = drift_origins(
        info, paths, f'{gitutil.merge_base(branch, source)}..{info.base}')
    if not origins:
        return {}, {}
    cited = drift_cited(source, branch)
    want = set(paths)
    partial = {}
    whole = {}
    seen = {}
    for path, hashes in sorted(origins.items()):
        for chash in sorted(hashes):
            if chash not in seen:
                if drift_arrived(chash, branch, cited):
                    seen[chash] = None
                else:
                    seen[chash] = drift_missing_parts(chash, want, branch)
            others = seen[chash]
            if others is None:
                continue
            subj = gitutil.commit_summaries([chash])[0].split(' ', 1)[-1]
            if others:
                partial.setdefault(path, []).append((chash, subj, others))
            else:
                whole[chash] = subj
    return partial, whole


def drift_absent_msg(area, paths, info, reasons):
    """Compose the commit message for restoring files upstream has

    Args:
        area (str): Area of the tree, e.g. 'arch/arm'
        paths (list of str): Files being restored
        info (DriftInfo): Result from drift_collect()
        reasons (dict): Parked commits by path, from drift_absent_reason()

    Return:
        str: Commit message
    """
    files = chr(10).join(f' - {path}' for path in paths)
    out = [f'{area}: Restore files which upstream has',
           '',
           'Upstream has these files and this tree never received them.',
           'Nothing was mangled on the way in: the change simply did not',
           'arrive, so this adds them back as upstream has them at',
           f'{info.base[:12]}',
           '']
    if reasons:
        named = sorted(set(reasons.values()))
        out += ['The commit which adds them is parked as a conflict, so this',
                'is work which was tried and set aside rather than lost:', '']
        out += [f' - {chash[:11]} {subj}' for chash, subj in named]
        out += ['']
    out += ['Note that a restored file may need a Makefile or Kconfig entry',
            'to be of any use, so this wants a build before it is merged.',
            '',
            f'This restores {len(paths)} file(s):',
            files, '']
    return chr(10).join(out)


def drift_commit_msg(area, paths, info, whole=None):
    """Compose the commit message for a revert of drift in one area

    Args:
        area (str): Area of the tree the revert covers, e.g. 'drivers/video'
        paths (list of str): Files being reverted
        info (DriftInfo): Result from drift_collect()
        whole (dict): Maps the hash of each upstream commit which never
            arrived, and which the revert brings in whole, to its subject

    Return:
        str: Commit message
    """
    hunks = sum(sum(1 for vdt in info.verdicts.get(path, [])
                    if vdt.state == drift.DRIFT) for path in paths)
    files = '\n'.join(f' - {path}' for path in paths)
    msg = (
        f'{area}: Drop unintended deltas from upstream\n'
        '\n'
        'These deltas differ from upstream but no downstream commit accounts\n'
        'for them, so they crept in while cherry-picking, most likely through\n'
        'a conflict resolution.  Put the affected hunks back to what upstream\n'
        f'has at {info.base[:12]}\n'
        '\n')
    if whole:
        commits = '\n'.join(f' - {chash[:11]} {subj}'
                             for chash, subj in sorted(whole.items()))
        msg += ('Some of these lines come from upstream commits which never\n'
                'arrived here, so this brings in their change as well:\n'
                f'{commits}\n'
                '\n')
    return msg + (f'This reverts {hunks} hunk(s) in {len(paths)} file(s):\n'
                  f'{files}\n')


def drift_decline_partial(info, area, paths, args):
    """Leave out the files whose revert would split an upstream commit

    Args:
        info (DriftInfo): Result from drift_collect()
        area (str): Area of the tree, e.g. 'drivers/clk'
        paths (list of str): Files to revert
        args (Namespace): Parsed arguments with 'source' and 'branch'

    Return:
        tuple:
            list of str: The files still to revert
            dict: Result from drift_partial() of the commits brought in whole
    """
    partial, whole = drift_partial(info, paths, args.source, args.branch)
    if not partial:
        return paths, whole
    tout.warning(f'{area}: declining {len(partial)} file(s) which would '
                 'apply only part of an upstream commit which never arrived:')
    shown = sorted(partial.items())[:DECLINE_SHOWN]
    for path, splits in shown:
        chash, subj, others = splits[0]
        tout.warning(f'  {path}: part of {chash[:11]} {subj}')
        tout.warning(f'    its change to {len(others)} other file(s) is '
                     f'missing too, e.g. {others[0]}')
        tout.warning(f'    run: pickman pick {chash[:11]}')
    if len(partial) > len(shown):
        tout.warning(f'  ... and {len(partial) - len(shown)} more (showing '
                     f'{len(shown)} of {len(partial)})')
    paths = [path for path in paths if path not in partial]
    if not paths:
        tout.warning(f'{area}: nothing left to revert, skipping')
    return paths, whole


# pylint: disable-next=too-many-arguments,too-many-locals,too-many-branches
def drift_revert_area(info, area, paths, branch, msg=None, missing=False,
                      build_cmd=None, max_boards=0):
    """Create a branch which reverts the drift in one area of the tree

    Args:
        info (DriftInfo): Result from drift_collect()
        area (str): Area of the tree, e.g. 'drivers/video'
        paths (list of str): Files to revert
        branch (str): Downstream branch to base the revert on
        msg (str): Commit message, or None to describe it as drift
        missing (bool): True to restore files upstream has, rather than
            revert drift hunks
        build_cmd (str): Command to check the reverted tree builds, or None
            to commit without checking
        max_boards (int): Most boards to build with buildman as well, since
            the build command may not compile these files at all; 0 for none

    Return:
        tuple:
            str: Name of the branch created, or None on failure
            list of str: Files which a failed board build names, so that the
                rest can be tried again without them
    """
    name = ('missing-' if missing else 'drift-') + area.replace('/', '-')
    if gitutil.branch_exists(name):
        tout.info(f'Deleting existing branch {name}')
        gitutil.delete_branch(name)
    gitutil.create_branch(name, branch)

    # Choose now, with the branch checked out, since the drift's line numbers
    # are those of the branch rather than of whatever was checked out before
    boards = []
    if build_cmd and max_boards:
        boards, unbuilt = drift_choose_boards(info, paths, max_boards)
        if boards:
            tout.info(f"  also building {', '.join(boards)}, which compile "
                      'these files')
        if unbuilt:
            # Either no board builds these lines, or the limit left it out
            tout.info(f'  {len(unbuilt)} file(s) not built by any of those, '
                      f'e.g. {unbuilt[0]}')

    wanted = set(paths)
    fdiffs = [fdiff for fdiff in info.fdiffs if fdiff.path in wanted]
    states = (drift.ABSENT,) if missing else (drift.DRIFT,)
    patch = drift.build_patch(fdiffs, info.verdicts, states)

    if patch:
        with tempfile.NamedTemporaryFile(mode='w', suffix='.patch',
                                         errors='surrogateescape',
                                         delete=False) as fpath:
            fpath.write(patch)
            pname = fpath.name
        try:
            # The patch runs upstream-to-downstream, so reverse it to take the
            # tree back towards upstream.  Whitespace complaints are upstream's
            # to deal with: the point here is to match it exactly
            gitutil.apply_patch(pname, reverse=True, whitespace='nowarn')
        except Exception as exc:  # pylint: disable=broad-except
            what = 'restore' if missing else 'revert drift in'
            tout.error(f'Failed to {what} {area}: {exc}')
            return None, []
        finally:
            os.unlink(pname)

    # A binary file cannot be reverted hunk by hunk, so take upstream's whole
    binaries = [path for path in paths if path in info.binary]
    if binaries:
        gitutil.checkout_paths(info.base, binaries)

    # Commit these paths and no others, so that anything else in the tree is
    # left where it is
    # Check before committing: a revert can remove something another file
    # still uses, and the identifier check cannot see every such name
    culprits = []
    errors = None
    if build_cmd:
        built, errors = drift_build_ok(build_cmd)
        if built:
            errors = None
    if errors is None and boards:
        broken, culprits = drift_check_boards(boards, paths)
        if broken:
            errors = chr(10).join(f'{board}: {text}'
                                  for board, text in broken.items())
    if errors is not None:
        tout.error(f'{area}: the revert does not build, so it is not '
                   'worth a merge request:')
        for line in errors.splitlines():
            tout.error(f'    {line}')
        # Put the working tree back and drop the branch, which has no
        # commit on it yet
        run_git(['reset', '--hard'])
        gitutil.checkout_branch(branch)
        gitutil.delete_branch(name)
        return None, culprits

    gitutil.add(paths)
    gitutil.commit_paths(msg or drift_commit_msg(area, paths, info), paths)
    return name, []


def do_drift_fix(args, dbs):
    """Revert drift back to upstream, one area of the tree at a time

    Args:
        args (Namespace): Parsed arguments with 'source', 'branch', 'count',
            'paths', 'unambiguous', 'push', 'remote' and 'target' attributes
        dbs (Database): Database instance

    Return:
        int: 0 on success, 1 on failure
    """
    # pylint: disable=too-many-locals,too-many-branches,too-many-statements
    # pylint: disable=too-many-return-statements
    # Branches are created and patches applied below, so anything left lying
    # around in the working tree would be swept along with it
    if gitutil.has_uncommitted_changes():
        tout.error('Working tree has uncommitted changes - commit or stash '
                   'them first')
        return 1

    info = drift_collect(dbs, args.source, args.branch, not args.shallow)
    if not info:
        return 1

    missing = getattr(args, 'missing', False)
    if missing:
        bad = drift_absent_paths(info)
        if not bad:
            tout.info('No files missing from upstream ✓')
            return 0
    else:
        bad = drift_paths(info)
        if not bad:
            tout.info('No drift from upstream ✓')
            return 0

    bad = drift_select(bad, info, getattr(args, 'paths', None),
                       getattr(args, 'unambiguous', False))
    if not bad:
        tout.info('Nothing to fix with the filters given')
        return 0

    areas = drift.group_by_area([path for path, _ in bad])
    todo = list(areas.items())[:args.count]
    if len(areas) > len(todo):
        tout.info(f'{len(areas)} area(s) have drift, fixing {len(todo)} - '
                  'run again for the rest')

    build_cmd = drift_build_cmd(args)
    if build_cmd:
        tout.info(f"Each area is checked with '{build_cmd}'; --no-build "
                  'turns that off.  Passing means the check passed, not that '
                  'the revert is right')
        # If the check cannot pass the tree as it stands, nothing it says
        # about a reverted tree means anything - and every area would decline,
        # which looks like caution rather than a broken command
        tout.info('  checking it passes on the tree as it is...')
        built, errors = drift_build_ok(build_cmd)
        if not built:
            tout.error('That command fails on the unmodified tree, so its '
                       'verdict on a revert would be meaningless:')
            for line in errors.splitlines():
                tout.error(f'    {line}')
            return 1

    orig = gitutil.current_branch()
    ret = 0
    try:
        for area, paths in todo:
            tout.info(f'{area}: reverting {len(paths)} file(s)')
            held = ({} if missing else
                    drift_load_bearing(info, paths, args.branch))
            if held:
                tout.warning(f'{area}: declining {len(held)} file(s) whose '
                             'revert would change or remove something still '
                             'in use:')
                shown = sorted(held.items())[:DECLINE_SHOWN]
                for path, users in shown:
                    name, user, verb = users[0]
                    tout.warning(f'  {path}: {verb} {name}, still used by '
                                 f'{user}')
                if len(held) > len(shown):
                    tout.warning(f'  ... and {len(held) - len(shown)} more '
                                 f'(showing {len(shown)} of {len(held)})')
                paths = [path for path in paths if path not in held]
                if not paths:
                    tout.warning(f'{area}: nothing left to revert, skipping')
                    continue
            dead = {} if missing else drift_dead_hooks(info, paths,
                                                       args.branch)
            if dead:
                tout.warning(f'{area}: declining {len(dead)} file(s) whose '
                             'revert would add a function nothing here calls:')
                for path, hooks in sorted(dead.items())[:DECLINE_SHOWN]:
                    name, caller = hooks[0]
                    tout.warning(f'  {path}: {name}(), which upstream calls '
                                 f'from {caller}')
                paths = [path for path in paths if path not in dead]
                if not paths:
                    tout.warning(f'{area}: nothing left to revert, skipping')
                    continue
            if missing:
                sid = dbs.source_get_id(args.source)
                absent = {path for path, _ in drift_absent_paths(info)}
                origin = drift_absent_origin(dbs, sid, args.source, paths)
                partial = drift_absent_partial(origin, absent)
                if partial:
                    tout.warning(f'{area}: declining {len(partial)} file(s) '
                                 'which would apply only part of a commit:')
                    for path in sorted(partial)[:DECLINE_SHOWN]:
                        chash, _, where, others, changed = partial[path]
                        tout.warning(
                            f'  {path} ({where}): applies only part of '
                            f'{chash[:11]} - {len(others)} file(s) still '
                            f'absent and {len(changed)} it also changes')
                        tout.warning(f'    run: pickman pick {chash[:11]}')
                    if len(partial) > DECLINE_SHOWN:
                        tout.warning(f'  ... and {len(partial) - DECLINE_SHOWN}'
                                     f' more (showing {DECLINE_SHOWN} of '
                                     f'{len(partial)})')
                    paths = [path for path in paths if path not in partial]
                    if len(partial) > len(paths):
                        tout.info('  most of these want picking rather than '
                                  'restoring, which is the tool working')
                    if not paths:
                        tout.warning(f'{area}: nothing left to restore, '
                                     'skipping')
                        continue
                reasons = {path: (rec[0], rec[1])
                           for path, rec in origin.items() if path in paths}
                msg = drift_absent_msg(area, paths, info, reasons)
            else:
                paths, whole = drift_decline_partial(info, area, paths, args)
                if not paths:
                    continue
                msg = drift_commit_msg(area, paths, info, whole)
            max_boards = getattr(args, 'max_boards', DEFAULT_MAX_BOARDS)
            name, culprits = drift_revert_area(info, area, paths, args.branch,
                                               msg, missing, build_cmd,
                                               max_boards)
            if not name and culprits and len(culprits) < len(paths):
                # The errors name the files at fault, so the rest of the
                # area is still worth having
                tout.warning(f'{area}: trying again without '
                             f"{', '.join(culprits)}, which the errors name")
                paths = [path for path in paths if path not in culprits]
                if missing:
                    msg = drift_absent_msg(area, paths, info, reasons)
                else:
                    msg = drift_commit_msg(area, paths, info, whole)
                name, _ = drift_revert_area(info, area, paths, args.branch,
                                            msg, missing, build_cmd,
                                            max_boards)
            if not name:
                ret = 1
                continue
            if args.push:
                title = (f'{area}: Restore files which upstream has' if missing
                         else f'{area}: Drop unintended deltas from upstream')
                desc = msg
                if not push_mr(args, name, title, desc):
                    ret = 1
            else:
                tout.info(f'  Created branch {name}')
    finally:
        if gitutil.current_branch() != orig:
            gitutil.checkout_branch(orig)

    return ret


def status_backlog(last_commit, source):
    """Count the upstream work not yet brought into the downstream branch

    Args:
        last_commit (str): Last commit cherry-picked from the source
        source (str): Source branch name, e.g. 'us/master'

    Return:
        tuple:
            int: Number of series (first-parent merges) remaining
            int: Number of non-merge commits remaining
    """
    rng = f'{last_commit}..{source}'
    merges = gitutil.count_revs(None, rng, first_parent=True, merges=True)
    commits = gitutil.count_revs(None, rng, merges=False)
    return merges, commits


def status_parked(dbs, source_id, statuses=PARKED):
    """Get the commits parked as conflicts for a source, oldest first

    A parked conflict is a commit which pickman tried to cherry-pick, hit a
    conflict on and moved past.  Its change is then missing from the
    downstream branch until something else applies it - silently, with no
    merge request and no CI failure - so the backlog is worth surfacing.  The
    commit id stands in for age, since there is no timestamp: a lower id was
    added earlier.

    A commit which is picked but whose branch cannot be pushed, or put in a
    merge request, is just as missing, so is parked too.

    Args:
        dbs (Database): Database instance
        source_id (int): Source branch id
        statuses (tuple of str): Statuses to include

    Return:
        list of tuple: (id, chash, subject) for each parked commit, oldest
            (lowest id) first
    """
    recs = [rec for status in statuses
            for rec in dbs.commit_get_by_source(source_id, status)]
    return sorted((rec[0], rec[1], rec[4]) for rec in recs)


def parked_overlap(parked, commits):
    """Find where commits about to be applied touch parked-conflict files

    A parked commit's change is missing from the tree.  A later commit which
    touches the same file may be adjusting something the parked one was
    supposed to add, so applying it alone leaves the tree with half the work -
    it still builds, CI stays green, and nothing says a thing.  That is how a
    board came to hang for months on a missing linker-script alignment.

    Args:
        parked (list of tuple): (id, hash, subject) from status_parked()
        commits (list of CommitInfo): Commits about to be applied

    Return:
        dict: Maps each shared path to the list of (hash, subject) parked
            commits which touch it, for the paths the new commits also touch
    """
    if not parked or not commits:
        return {}

    parked_paths = {}
    for _, chash, subj in parked:
        for _, files in gitutil.log_commits_with_files(f'{chash}^!'):
            for path in files:
                parked_paths.setdefault(path, []).append((chash, subj))

    shared = {}
    for commit in commits:
        for _, files in gitutil.log_commits_with_files(f'{commit.hash}^!'):
            for path in files:
                if path in parked_paths:
                    shared[path] = parked_paths[path]
    return shared


def parked_overlap_note(shared):
    """Describe an overlap with parked commits, for a merge request

    Args:
        shared (dict): Result from parked_overlap()

    Return:
        str: Text to add to the merge request, or '' if there is no overlap
    """
    if not shared:
        return ''
    seen = {}
    for path, owners in sorted(shared.items()):
        for chash, subj in owners:
            seen.setdefault((chash, subj), []).append(path)

    out = ['### Touches files which parked conflicts also touch', '',
           'These commits were parked as conflicts, so their change is '
           'missing from the tree. A commit here may be adjusting something '
           'one of them was meant to add:', '']
    for (chash, subj), paths in sorted(seen.items(), key=lambda it: it[0][1]):
        out.append(f'- `{chash[:11]}` {subj}')
        for path in sorted(paths)[:5]:
            out.append(f'  - {path}')
        if len(paths) > 5:
            out.append(f'  - ... and {len(paths) - 5} more')
    return '\n'.join(out) + '\n'


def parked_retry(dbs, parked, branch, dry_run=False):
    """Try each parked commit again against the current tree

    A conflict is often only true of the tree as it stood at the time: once
    the change it clashed with has itself been picked, the commit applies
    cleanly.  Retrying costs nothing and lands work which would otherwise sit
    missing for good.

    The retry is a plain cherry-pick, with no agent. So an unpushed commit
    which needed the agent to resolve a conflict conflicts again, and is then
    parked as a conflict, which says what it is. The commits which apply are
    only recorded as applied once they are in a merge request, by the caller.

    If the tree has a split config, each commit which applies is adapted to
    it as the agent would do, with split_amend().

    Merges are left alone, since a merge carries no change of its own.

    Args:
        dbs (Database): Database instance
        parked (list of tuple): (id, hash, subject) from status_parked()
        branch (str): Branch to base the retry on, e.g. 'ci/master'
        dry_run (bool): True to report what would apply, keeping nothing

    Return:
        tuple:
            list of tuple: The (id, hash, subject) which now apply
            list of tuple: Those which still conflict
            str: Name of the branch holding them, or None if nothing applied
                or this is a dry run
    """
    todo = [rec for rec in parked if not rec[2].startswith('Merge')]
    skipped = len(parked) - len(todo)
    if skipped:
        tout.info(f'  ignoring {skipped} merge(s), which carry no change')

    name = 'parked-retry'
    if gitutil.branch_exists(name):
        gitutil.delete_branch(name)
    gitutil.create_branch(name, branch)
    split = not dry_run and uses_split_config(branch)

    applied = []
    still = []
    for rec in todo:
        chash = rec[1]
        if not gitutil.ref_exists(f'{chash}^{{commit}}'):
            tout.warning(f'  #{rec[0]} {chash[:11]}: gone from the repo')
            still.append(rec)
            continue
        try:
            run_git(['cherry-pick', '-x', chash])
        except Exception:  # pylint: disable=broad-except
            # Still conflicts, so put it back and move on to the next
            _abort_in_progress()
            still.append(rec)
            continue
        applied.append(rec)
        note = split_amend() if split else ''
        if note:
            tout.info(f'  #{rec[0]} {chash[:11]}: {note}')

    if applied and not dry_run and not keep_version_ok(branch, name):
        gitutil.checkout_branch(branch)
        gitutil.delete_branch(name)
        return [], parked, None
    if not dry_run:
        set_status(dbs, [rec[1] for rec in still], 'conflict')
    if dry_run or not applied:
        gitutil.checkout_branch(branch)
        gitutil.delete_branch(name)
        return applied, still, None
    return applied, still, name


def _parked_keep(args, dbs, parked, result):
    """Report a retry of parked commits and keep what now applies

    This runs while the retry branch is checked out, since push_branch()
    only pushes HEAD.

    A parked merge is not retried, since it carries no change. One which is
    unpushed would otherwise stay so for good, so it goes into the merge
    request with the commits.

    Args:
        args (Namespace): Parsed arguments, as for do_parked()
        dbs (Database): Database instance
        parked (list of tuple): (id, hash, subject) from status_parked()
        result (tuple): (applied, still, name) from parked_retry()

    Return:
        bool: True if all is well, False if the branch cannot be pushed or
            put in a merge request
    """
    applied, still, name = result
    tout.info('')
    tout.info(f'{len(applied)} now apply cleanly, {len(still)} still conflict')
    for cid, _, subj in applied:
        tout.info(f'  applies: #{cid} {subj[:60]}')

    if args.dry_run:
        tout.info('')
        tout.info('Dry run, so nothing was kept')
    elif name:
        tout.info('')
        note = split_note(args.branch, name)
        if args.push:
            title = f'[pickman] Retry {len(applied)} parked conflict(s)'
            desc = ('These commits were parked as conflicts and apply '
                    'cleanly now that the tree has moved on.\n\n' +
                    '\n'.join(f'- {rec[1][:11]} {rec[2]}' for rec in applied))
            if note:
                desc += f'\n\n{note}'
            mr_url = push_mr(args, name, title, desc)
            if not mr_url:
                tout.error(f'Cannot push {name} or create its merge '
                           'request (see the error above), so the commits '
                           'stay parked')
                return False
            merges = [rec[1] for rec in parked if rec[2].startswith('Merge')
                      and dbs.commit_get(rec[1])[6] == UNPUSHED]
            record_mr(dbs, args.source, name, mr_url,
                      [rec[1] for rec in applied] + merges)
        else:
            tout.info(f'Created branch {name}; the commits stay parked until '
                      "it is in a merge request, e.g. with '--push'")
    return True


def do_parked(args, dbs):
    """Report the commits parked as conflicts, and optionally retry them

    Args:
        args (Namespace): Parsed arguments with 'source', 'branch', 'retry',
            'dry_run', 'push', 'remote' and 'target'
        dbs (Database): Database instance

    Return:
        int: 0 if nothing is parked, 1 if anything still is, so that this can
            be used as a check
    """
    source = args.source
    source_id = dbs.source_get_id(source)
    if not source_id:
        tout.error(f"Source '{source}' not found - use 'pickman add-source'")
        return 1

    parked = status_parked(dbs, source_id)
    if not parked:
        tout.info(f'No parked conflicts for {source} ✓')
        return 0

    merges = sum(1 for _, _, subj in parked if subj.startswith('Merge'))
    tout.info(f'{len(parked)} parked conflict(s) for {source}, {merges} of '
              'them merges:')
    for cid, chash, subj in parked:
        tout.info(f'  #{cid} {chash[:11]} {subj[:60]}')

    if not args.retry:
        tout.info('')
        tout.info("Each of these is missing from the tree; '--retry' tries "
                  'them again')
        return 1

    # A retry checks out a branch and cherry-picks onto it, so anything left
    # lying around in the working tree would be swept along with it
    if gitutil.has_uncommitted_changes():
        tout.error('Working tree has uncommitted changes - commit or stash '
                   'them first')
        return 1

    tout.info('')
    tout.info(f'Retrying against {args.branch}...')
    orig = gitutil.current_branch()
    try:
        applied, still, name = parked_retry(dbs, parked, args.branch,
                                            args.dry_run)
        # Only HEAD can be pushed, so keep the retry branch checked out
        ok = _parked_keep(args, dbs, parked, (applied, still, name))
    finally:
        if gitutil.current_branch() != orig and gitutil.branch_exists(orig):
            gitutil.checkout_branch(orig)
    return 1 if still or not ok else 0


def parked_warning(source, parked):
    """Build a one-line warning about parked conflicts

    Args:
        source (str): Source branch name
        parked (list): Result from status_parked()

    Return:
        str: A short warning, or None if nothing is parked
    """
    if not parked:
        return None
    merges = sum(1 for _, _, subj in parked if subj.startswith('Merge'))
    return (f'{len(parked)} parked conflict(s) for {source} ({merges} '
            f"merges) not landed - run 'pickman status {source}' to review")


def do_status(args, dbs):  # pylint: disable=too-many-locals
    """Summarise the downstream branch against the upstream source

    Reports the upstream series not yet brought in, the commits parked as
    conflicts and so silently missing, and the drift in the downstream branch
    which should be resynced to upstream.  The refs are read as they are; run
    a fetch first for an up-to-date picture.

    Args:
        args (Namespace): Parsed arguments with 'source', 'branch', 'shallow'
            and 'upstream'
        dbs (Database): Database instance

    Return:
        int: 0 on success, 1 if the source is unknown
    """
    source = args.source
    deep = not args.shallow

    try:
        branch, base = resolve_compare(args)
    except ValueError as exc:
        tout.error(str(exc))
        return 1

    # An override supplies the base directly; otherwise use the tracked
    # position, or where another source has got to.  Everything below
    # compares against this same base
    last_commit, via = base, None
    if not base:
        last_commit, via = source_position(dbs, source)
    if not last_commit:
        tout.error(f"Source '{source}' not found - use 'pickman add-source'")
        return 1

    tout.info(f'Pickman status: {branch} vs {source}')
    tout.info('')

    # Forward backlog: what upstream has that has not been cherry-picked yet
    merges, commits = status_backlog(last_commit, source)
    pos = gitutil.commit_summary(last_commit)
    tip = gitutil.commit_summary(source)
    tout.info('Upstream backlog (to bring in):')
    tout.info(f'  source position: {pos}')
    if via:
        own = gitutil.commit_summary(dbs.source_get(source))
        tout.info(f'    (reached through {via}; own position: {own})')
    tout.info(f'  upstream tip:    {tip}')
    tout.info(f'  {merges} series remaining ({commits} non-merge commits)')
    tout.info('')

    # Parked conflicts: commits pickman tried, conflicted on and moved past.
    # Each one's change is missing until something applies it, so make the
    # backlog loud rather than let it sit silently in the database.  This is
    # shown before the drift scan, which can take minutes
    source_id = dbs.source_get_id(source)
    parked = status_parked(dbs, source_id) if source_id else []
    if parked:
        parked_merges = sum(1 for _, _, subj in parked
                            if subj.startswith('Merge'))
        tout.info('Parked conflicts (tried, not landed):')
        tout.info(f'  {len(parked)} commit(s) parked as conflict, '
                  f'{parked_merges} of them merges')
        tout.info('  each parked change is silently missing until something '
                  'applies it')
        tout.info('  oldest still outstanding:')
        for cid, chash, subj in parked[:5]:
            tout.info(f'    #{cid} {chash[:11]} {subj[:55]}')
        if len(parked) > 5:
            tout.info(f'    ... and {len(parked) - 5} more')
        tout.info('')

    # Cleanup backlog: drift in the downstream branch, to resync to upstream
    info = drift_collect(dbs, source, branch, deep, base=last_commit)
    if not info:
        return 1
    states = drift_state_counts(info)
    bad = drift_paths(info)
    depth = 'deep' if deep else 'shallow estimate, drop -s for the full count'
    tout.info('Drift (to resync to upstream):')
    tout.info(f'  {len(info.fdiffs)} file(s) differ from upstream '
              f'{info.base[:12]}')
    tout.info(f'  {states[drift.DRIFT]} spurious hunk(s) in {len(bad)} '
              f'file(s) ({depth})')
    tout.info(f'  {drift_percent(states):.0f}% of the divergence is drift')
    if bad:
        tout.info(f"  run 'pickman drift {source}' for detail")

    return 0


def _check_subtree_merge(merge_hash):
    """Check if a merge commit is a subtree merge.

    Returns:
        tuple: (name, tag) where name is the subtree name (or None for
            unknown paths), or None if not a subtree merge
    """
    subject = run_git(['log', '-1', '--format=%s', merge_hash])
    match = RE_SUBTREE_MERGE.match(subject)
    if not match:
        return None
    tag = match.group(1)
    path = match.group(2)
    return SUBTREE_NAMES.get(path), tag


def find_unprocessed_commits(dbs, last_commit, source, merge_hashes):
    """Find the first merge with unprocessed commits

    Walks through the merge hashes in order, looking for one that has
    commits not yet tracked in the database. Decomposes mega-merges
    (merges containing sub-merges) into individual batches.

    Args:
        dbs (Database): Database instance
        last_commit (str): Hash of the last cherry-picked commit
        source (str): Source branch name, or the ref to stop at
        merge_hashes (list): List of merge commit hashes to check

    Returns:
        NextCommitsInfo: Info about the next commits to process
    """
    prev_commit = last_commit
    skipped_merges = False
    for merge_hash in merge_hashes:
        # Check for subtree merge (e.g. dts/upstream update)
        result = _check_subtree_merge(merge_hash)
        if result is not None:
            # Take any mainline commits before the subtree merge first,
            # since the subtree update does not include them
            commits = _mega_get_batch(dbs, prev_commit, f'{merge_hash}^1')
            if commits:
                return NextCommitsInfo(commits, True, commits[-1].hash)
            name, tag = result
            if name:
                return NextCommitsInfo([], True, merge_hash,
                                       (name, tag))
            # Unknown subtree path - skip past it
            prev_commit = merge_hash
            skipped_merges = True
            continue

        # Check for mega-merge (contains sub-merges)
        sub_merges = detect_sub_merges(merge_hash)
        if sub_merges:
            commits, advance_to = decompose_mega_merge(
                dbs, prev_commit, merge_hash, sub_merges)
            if commits:
                return NextCommitsInfo(commits, True, advance_to)
            # All sub-merges done, skip past this mega-merge
            prev_commit = merge_hash
            skipped_merges = True
            continue

        # Get all commits from prev_commit to this merge
        log_output = run_git([
            'log', '--reverse', '--format=%H|%h|%an|%s|%P',
            f'{prev_commit}..{merge_hash}'
        ])

        if not log_output:
            prev_commit = merge_hash
            continue

        # Parse commits, filtering out those already in database
        all_commits = parse_log_output(log_output, has_parents=True)
        commits = [c for c in all_commits
                   if not dbs.commit_get(c.hash)]

        if commits:
            return NextCommitsInfo(commits, True, merge_hash)

        # All commits in this merge are processed, skip to next
        prev_commit = merge_hash
        skipped_merges = True

    # No merges with unprocessed commits, check remaining commits
    log_output = run_git([
        'log', '--reverse', '--format=%H|%h|%an|%s|%P',
        f'{prev_commit}..{source}'
    ])

    if not log_output:
        # If we skipped merges, advance past them
        advance_to = prev_commit if skipped_merges else None
        return NextCommitsInfo([], False, advance_to)

    all_commits = parse_log_output(log_output, has_parents=True)
    commits = [c for c in all_commits if not dbs.commit_get(c.hash)]

    return NextCommitsInfo(commits, False, None)


def get_next_commits(dbs, source, tip=None):
    """Get the next set of commits to cherry-pick from a source

    Finds commits between the last cherry-picked commit and the next merge
    commit on the first-parent (mainline) chain of the source branch.
    Skips merges whose commits are already tracked in the database (from
    pending MRs). Decomposes mega-merges (merges containing sub-merges)
    into individual sub-merge batches.

    Args:
        dbs (Database): Database instance
        source (str): Source branch name
        tip (str): Ref to stop at, or None for the tip of the source

    Returns:
        tuple: (NextCommitsInfo, error_msg) where error_msg is None
            on success
    """
    tip = tip or source

    # Get the last cherry-picked commit from database
    last_commit = dbs.source_get(source)

    if not last_commit:
        return None, f"Source '{source}' not found in database"

    # Get all first-parent commits to find merges
    fp_output = run_git([
        'log', '--reverse', '--first-parent', '--format=%H|%h|%an|%s|%P',
        f'{last_commit}..{tip}'
    ])

    if not fp_output:
        return NextCommitsInfo([], False, None), None

    # Build list of merge hashes on the first-parent chain
    merge_hashes = []
    for line in fp_output.split('\n'):
        if not line:
            continue
        parts = line.split('|')
        parents = parts[-1].split()
        if len(parents) > 1:
            merge_hashes.append(parts[0])

    return find_unprocessed_commits(
        dbs, last_commit, tip, merge_hashes), None


def get_commits_for_pick(commit_spec):
    """Get commits to cherry-pick from a commit specification

    Supports two formats:
    - Commit range: 'hash1..hash2' returns all commits in that range
    - Merge commit: Returns all non-merge commits that were part of the merge

    Args:
        commit_spec (str): Either 'hash1..hash2' for a range, or a single
            hash (which if it's a merge, gets all its child commits)

    Returns:
        tuple: (list of CommitInfo, error_message) - error_message is None
            on success
    """
    commits = None
    err = None

    if '..' in commit_spec:
        # Commit range format: hash1..hash2
        try:
            log_output = run_git([
                'log', '--reverse', '--format=%H|%h|%an|%s',
                commit_spec
            ])
            if log_output:
                commits = parse_log_output(log_output)
            else:
                commits, err = [], f"No commits found in range: {commit_spec}"
        except Exception:  # pylint: disable=broad-except
            err = f"Invalid commit range: {commit_spec}"
    else:
        # Single commit - check if it's a merge
        try:
            parents = run_git(['rev-parse', f'{commit_spec}^@'])
            parent_list = parents.strip().split('\n') if parents.strip() else []

            if len(parent_list) < 2:
                # Not a merge - return just this commit
                log_output = run_git(['log', '-1', '--format=%H|%h|%an|%s',
                                      commit_spec])
                commits = parse_log_output(log_output)
            else:
                # It's a merge - get commits from the merged branch
                # parent_list[0] is main branch, parent_list[1] is merged branch
                log_output = run_git([
                    'log', '--reverse', '--format=%H|%h|%an|%s',
                    f'^{parent_list[0]}', parent_list[1]
                ])
                if log_output:
                    commits = parse_log_output(log_output)
                else:
                    commits = []
                    err = f"No commits found in merge: {commit_spec}"
        except Exception:  # pylint: disable=broad-except
            err = f"Invalid commit: {commit_spec}"

    return commits, err


def detect_sub_merges(merge_hash):
    """Check if a merge commit contains sub-merges

    Examines the second parent's first-parent chain to find merge commits
    (sub-merges) within a larger merge.

    Args:
        merge_hash (str): Hash of the merge commit to check

    Returns:
        list: List of sub-merge hashes in chronological order, or empty
            list if not a merge or has no sub-merges
    """
    # Get parents of the merge
    try:
        parents = run_git(['rev-parse', f'{merge_hash}^@'])
    except command.CommandExc:
        return []

    parent_list = parents.strip().split('\n')
    if len(parent_list) < 2:
        return []

    first_parent = parent_list[0]
    second_parent = parent_list[1]

    # Find merges on the second parent's first-parent chain
    try:
        out = run_git([
            'log', '--reverse', '--first-parent', '--merges',
            '--format=%H', f'^{first_parent}', second_parent
        ])
    except command.CommandExc:
        return []

    if not out:
        return []

    return [line for line in out.split('\n') if line]


def _mega_preadd(dbs, merge_hash):
    """Pre-add a mega-merge commit to the database as 'skipped'.

    This prevents the mega-merge from appearing as an orphan commit.
    Does nothing if the commit already exists in the database.
    """
    if dbs.commit_get(merge_hash):
        return

    source_id = None
    sources = dbs.source_get_all()
    if sources:
        source_id = dbs.source_get_id(sources[0][0])
    if source_id:
        info = run_git(['log', '-1', '--format=%s|%an', merge_hash])
        parts = info.split('|', 1)
        subject = parts[0]
        author = parts[1] if len(parts) > 1 else ''
        dbs.commit_add(merge_hash, source_id, subject, author,
                       status='skipped')
        dbs.commit()


def _mega_get_batch(dbs, exclude_ref, include_ref):
    """Fetch a batch of unprocessed commits between two refs.

    Runs git log for the range ^exclude_ref include_ref, parses the
    output and filters out commits already in the database.

    Returns:
        list: CommitInfo tuples for unprocessed commits, may be empty
    """
    log_output = run_git([
        'log', '--reverse', '--format=%H|%h|%an|%s|%P',
        f'^{exclude_ref}', include_ref
    ])
    if not log_output:
        return []

    all_commits = parse_log_output(log_output, has_parents=True)
    return [c for c in all_commits if not dbs.commit_get(c.hash)]


def decompose_mega_merge(dbs, prev_commit, merge_hash, sub_merges):
    """Return the next unprocessed batch from a mega-merge

    Handles three phases:
    1. Mainline commits before the merge (prev_commit..merge^1)
    2. Sub-merge batches (one at a time, skipping processed ones)
    3. Remainder commits after the last sub-merge

    Pre-adds the mega-merge commit itself to DB as 'skipped' so it does
    not appear as an orphan commit.

    Args:
        dbs (Database): Database instance
        prev_commit (str): Hash of the last processed commit
        merge_hash (str): Hash of the mega-merge commit
        sub_merges (list): List of sub-merge hashes in chronological order

    Returns:
        tuple: (commits, advance_to) where:
            commits: list of CommitInfo tuples for the next batch
            advance_to: hash to advance source to, or None to stay put
    """
    parents = run_git(['rev-parse', f'{merge_hash}^@']).strip().split('\n')
    first_parent = parents[0]
    second_parent = parents[1]

    _mega_preadd(dbs, merge_hash)

    # Phase 1: mainline commits before the merge
    commits = _mega_get_batch(dbs, prev_commit, first_parent)
    if commits:
        return commits, first_parent

    # Phase 2: sub-merge batches
    prev_sub = first_parent
    for sub_hash in sub_merges:
        commits = _mega_get_batch(dbs, prev_sub, sub_hash)
        if commits:
            return commits, None
        prev_sub = sub_hash

    # Phase 3: remainder after the last sub-merge
    last_sub = sub_merges[-1] if sub_merges else first_parent
    commits = _mega_get_batch(dbs, last_sub, second_parent)
    if commits:
        return commits, None

    return [], None


def do_next_set(args, dbs):
    """Show the next set of commits to cherry-pick from a source

    Args:
        args (Namespace): Parsed arguments with 'source' attribute
        dbs (Database): Database instance

    Returns:
        int: 0 on success, 1 if source not found
    """
    source = args.source
    info, err = get_next_commits(dbs, source)

    if err:
        tout.error(err)
        return 1

    if not info.commits:
        tout.info('No new commits to cherry-pick')
        return 0

    if info.merge_found:
        tout.info(f'Next set from {source} '
                  f'({len(info.commits)} commits):')
    else:
        tout.info(f'Remaining commits from {source} '
                  f'({len(info.commits)} commits, no merge found):')

    for commit in info.commits:
        tout.info(f'  {commit.chash} {commit.subject}')

    return 0


def _next_fetch_merges(last_commit, source, count):
    """Fetch the next merge commits from a source.

    Returns:
        list: (hash, short_hash, subject) tuples, up to count entries
    """
    out = run_git([
        'log', '--reverse', '--first-parent', '--merges',
        '--format=%H|%h|%s',
        f'{last_commit}..{source}'
    ])

    if not out:
        return []

    merges = []
    for line in out.split('\n'):
        if not line:
            continue
        parts = line.split('|', 2)
        commit_hash = parts[0]
        chash = parts[1]
        subject = parts[2] if len(parts) > 2 else ''
        merges.append((commit_hash, chash, subject))
        if len(merges) >= count:
            break

    return merges


def _next_build_display(merges):
    """Build display list, expanding mega-merges into sub-merges.

    Each entry is (chash, subject, is_mega, sub_list) where sub_list
    is a list of (chash, subject) for mega-merge sub-merges.

    Returns:
        tuple: (display_list, total_sub_count)
    """
    display = []
    total_sub = 0
    for commit_hash, chash, subject in merges:
        sub_merges = detect_sub_merges(commit_hash)
        if sub_merges:
            sub_list = []
            for sub_hash in sub_merges:
                try:
                    info = run_git(
                        ['log', '-1', '--format=%h|%s', sub_hash])
                    parts = info.strip().split('|', 1)
                    sub_chash = parts[0]
                    sub_subject = parts[1] if len(parts) > 1 else ''
                except Exception:  # pylint: disable=broad-except
                    sub_chash = sub_hash[:11]
                    sub_subject = '(unknown)'
                sub_list.append((sub_chash, sub_subject))
            display.append((chash, subject, True, sub_list))
            total_sub += len(sub_list)
        else:
            display.append((chash, subject, False, None))

    return display, total_sub


def _next_show_merges(source, merges, display, total_sub):
    """Display the next-merges listing."""
    n_items = total_sub + len(merges) - len(
        [d for d in display if d[2]])
    tout.info(f'Next merges from {source} '
              f'({n_items} from {len(merges)} first-parent):')
    idx = 1
    for chash, subject, is_mega, sub_list in display:
        if is_mega:
            tout.info(f'  {chash} {subject} '
                      f'({len(sub_list)} sub-merges):')
            for sub_chash, sub_subject in sub_list:
                tout.info(f'    {idx}. {sub_chash} {sub_subject}')
                idx += 1
        else:
            tout.info(f'  {idx}. {chash} {subject}')
            idx += 1


def do_next_merges(args, dbs):
    """Show the next N merges to be applied from a source

    Args:
        args (Namespace): Parsed arguments with 'source' and 'count' attributes
        dbs (Database): Database instance

    Returns:
        int: 0 on success, 1 if source not found
    """
    source = args.source
    count = args.count

    last_commit = dbs.source_get(source)
    if not last_commit:
        tout.error(f"Source '{source}' not found in database")
        return 1

    merges = _next_fetch_merges(last_commit, source, count)
    if not merges:
        tout.info('No merges remaining')
        return 0

    display, total_sub = _next_build_display(merges)

    _next_show_merges(source, merges, display, total_sub)

    return 0


def do_count_merges(args, dbs):
    """Count total remaining merges to be applied from a source

    Args:
        args (Namespace): Parsed arguments with 'source' attribute
        dbs (Database): Database instance

    Returns:
        int: 0 on success, 1 if source not found
    """
    source = args.source

    # Get the last cherry-picked commit from database
    last_commit = dbs.source_get(source)

    if not last_commit:
        tout.error(f"Source '{source}' not found in database")
        return 1

    # Count merge commits on the first-parent chain
    fp_output = run_git([
        'log', '--first-parent', '--merges', '--oneline',
        f'{last_commit}..{source}'
    ])

    if not fp_output:
        tout.info('0 merges remaining')
        return 0

    count = len([line for line in fp_output.split('\n') if line])
    tout.info(f'{count} merges remaining from {source}')

    return 0


def missed_start(oldest, last_commit):
    """Find where pickman started on the first-parent chain of a source

    Takes the oldest commit in the database which the source contains, then
    searches the first-parent chain for the first commit to contain it. The
    commits before that one predate pickman.

    Args:
        oldest (list of str): Oldest commit of each source, oldest first
        last_commit (str): Current position of the source

    Returns:
        str: First-parent commit just before pickman started, or None if
            the source contains none of the commits
    """
    first = next((c for c in oldest if gitutil.is_ancestor(c, last_commit)),
                 None)
    if not first:
        return None
    chain = run_git(['rev-list', '--first-parent', '--reverse',
                     last_commit]).split()
    low, high = 0, len(chain) - 1
    while low < high:
        mid = (low + high) // 2
        if gitutil.is_ancestor(first, chain[mid]):
            high = mid
        else:
            low = mid + 1
    return chain[max(low - 1, 0)]


def do_missed(args, dbs):
    """Report commits from a source which pickman never considered

    Lists the commits between pickman's first commit and the current
    source position which have no row in the database. Since one source
    may take over from another, a row from any source counts.

    Args:
        args (Namespace): Parsed arguments with 'source' attribute
        dbs (Database): Database instance

    Returns:
        int: 0 on success, 1 if the source is not found
    """
    source = args.source
    last_commit = dbs.source_get(source)
    if not last_commit:
        tout.error(f"Source '{source}' not found in database")
        return 1
    start = missed_start(dbs.commit_get_oldest(), last_commit)
    if not start:
        tout.error(f"Cannot find where pickman started on '{source}'")
        return 1

    known = dbs.commit_get_hashes()
    out = run_git(['log', '--reverse', '--no-merges', '--format=%H|%h|%s',
                   f'{start}..{last_commit}'])
    missed = [line.split('|', 2) for line in out.splitlines()
              if line.split('|')[0] not in known]
    if not missed:
        tout.info(f'Every commit from {source} has a row in the database')
        return 0

    subjects = set(run_git(['log', '--no-merges', '--format=%s',
                            BRANCH_MASTER, f'^{start}']).splitlines())
    tout.info(f'{len(missed)} commit(s) from {source} have no row in the '
              'database, so pickman never considered them')
    for title, want in (('Not', False), ('Already', True)):
        group = [m for m in missed if (m[2] in subjects) == want]
        if group:
            tout.info(f'\n{title} on {BRANCH_MASTER} (by subject):')
            for _, chash, subject in group:
                tout.info(f'  {chash} {subject}')
    return 0


HISTORY_FILE = '.pickman-history'

# Tag added to MR title when skipped
SKIPPED_TAG = '[skipped]'


def parse_instruction(body):
    """Parse a pickman instruction from a comment body

    Recognizes instructions in these formats:
    - pickman <instruction>
    - pickman: <instruction>
    - @pickman <instruction>
    - @pickman: <instruction>

    Args:
        body (str): Comment body text

    Returns:
        str: The instruction (e.g., 'skip', 'unskip'), or None if not found
    """
    # Pattern matches: optional @, 'pickman', optional colon, then the command
    pattern = r'@?pickman:?\s+(\w+)'
    match = re.search(pattern, body.lower())
    if match:
        return match.group(1)
    return None


def has_instruction(body, instruction):
    """Check if a comment body contains a specific pickman instruction

    Args:
        body (str): Comment body text
        instruction (str): Instruction to check for (e.g., 'skip', 'unskip')

    Returns:
        bool: True if the comment contains the specified instruction
    """
    return parse_instruction(body) == instruction


def handle_unskip_comments(remote, mr_iid, title, unresolved, dbs):
    """Handle unskip comments on an MR

    Args:
        remote (str): Remote name
        mr_iid (int): Merge request IID
        title (str): Current MR title
        unresolved (list): List of unresolved comments
        dbs (Database): Database instance

    Returns:
        tuple: (handled, new_unresolved) where handled is True if unskip was
            processed and new_unresolved is the filtered comment list
    """
    unskip_comments = [c for c in unresolved
                       if has_instruction(c.body, 'unskip')]
    if not unskip_comments:
        return False, unresolved

    tout.info(f'MR !{mr_iid} has unskip request')

    # Update MR title to remove [skipped] tag
    if SKIPPED_TAG in title:
        new_title = title.replace(f'{SKIPPED_TAG} ', '')
        new_title = new_title.replace(SKIPPED_TAG, '')
        gitlab_api.update_mr_title(remote, mr_iid, new_title)
        tout.info(f'MR !{mr_iid} unskipped, will resume processing')

    # Mark unskip comments as processed
    for comment in unskip_comments:
        dbs.comment_mark_processed(mr_iid, comment.id)
    dbs.commit()

    # Reply to confirm the unskip
    gitlab_api.reply_to_mr(
        remote, mr_iid,
        'MR unskipped. Processing will resume on next poll.'
    )

    # Remove unskip comments from unresolved list for further processing
    new_unresolved = [c for c in unresolved
                      if not has_instruction(c.body, 'unskip')]
    return True, new_unresolved


def handle_skip_comments(remote, mr_iid, title, unresolved, dbs):
    """Handle skip comments on an MR

    Args:
        remote (str): Remote name
        mr_iid (int): Merge request IID
        title (str): Current MR title
        unresolved (list): List of unresolved comments
        dbs (Database): Database instance

    Returns:
        bool: True if skip was processed
    """
    skip_comments = [c for c in unresolved
                     if has_instruction(c.body, 'skip')]
    if not skip_comments:
        return False

    tout.info(f'MR !{mr_iid} has skip request, marking as skipped')

    # Update MR title to add [skipped] tag
    if SKIPPED_TAG not in title:
        new_title = f'{SKIPPED_TAG} {title}'
        gitlab_api.update_mr_title(remote, mr_iid, new_title)

    # Mark skip comments as processed
    for comment in skip_comments:
        dbs.comment_mark_processed(mr_iid, comment.id)
    dbs.commit()

    # Reply to confirm the skip
    gitlab_api.reply_to_mr(
        remote, mr_iid,
        'MR marked as skipped. Use `pickman unskip` or manually '
        'remove [skipped] from the title to resume processing.'
    )
    return True


def format_history(source, commits, branch_name):
    """Format a summary of the cherry-pick operation

    Args:
        source (str): Source branch name
        commits (list): list of CommitInfo tuples
        branch_name (str): Name of the cherry-pick branch

    Returns:
        str: Formatted summary text
    """
    commit_list = '\n'.join(
        f'- {c.chash} {c.subject}'
        for c in commits
    )

    return f"""## {date.today()}: {source}

Branch: {branch_name}

Commits:
{commit_list}"""


def get_history(fname, source, commits, branch_name, conv_log):
    """Read, update and write history file for a cherry-pick operation

    Args:
        fname (str): History filename to read/write
        source (str): Source branch name
        commits (list): list of CommitInfo tuples
        branch_name (str): Name of the cherry-pick branch
        conv_log (str): The agent's conversation output

    Returns:
        tuple: (content, commit_msg) where content is the updated history
            and commit_msg is the git commit message
    """
    summary = format_history(source, commits, branch_name)
    entry = f"""{summary}

### Conversation log
{conv_log}

---

"""

    # Read existing content
    existing = ''
    if os.path.exists(fname):
        existing = tools.read_file(fname, binary=False)
        # Remove existing entry for this branch (from ## header to ---)
        pattern = rf'## [^\n]+\n\nBranch: {re.escape(branch_name)}\n.*?---\n\n'
        existing = re.sub(pattern, '', existing, flags=re.DOTALL)

    content = existing + entry

    # Write updated history file
    tools.write_file(fname, content, binary=False)

    # Generate commit message
    commit_msg = (f'pickman: Record cherry-pick of {len(commits)} commits '
                  f'from {source}\n\n')
    commit_msg += '\n'.join(f'- {c.chash} {c.subject}' for c in commits)

    return content, commit_msg


def write_history(source, commits, branch_name, conv_log):
    """Write an entry to the pickman history file and commit it

    The entry belongs on the cherry-pick branch, but the agent may leave HEAD
    elsewhere, e.g. detached at someone else's work. So check out the branch
    first, and stop rather than commit anywhere else.

    Args:
        source (str): Source branch name
        commits (list): list of CommitInfo tuples
        branch_name (str): Name of the cherry-pick branch
        conv_log (str): The agent's conversation output

    Returns:
        bool: True if the entry is committed, False if the branch cannot be
            checked out cleanly
    """
    try:
        if run_git(['rev-parse', '--abbrev-ref', 'HEAD']) != branch_name:
            run_git(['checkout', branch_name])
        dirty = run_git(['status', '--porcelain', '--untracked-files=no'])
    except command.CommandExc:
        dirty = True
    if dirty:
        tout.error(f'Cannot check out {branch_name} cleanly, so its '
                   f'{HISTORY_FILE} entry is not committed')
        return False

    _, commit_msg = get_history(HISTORY_FILE, source, commits, branch_name,
                                conv_log)

    # Commit the history file (use -f in case .gitignore patterns match)
    run_git(['add', '-f', HISTORY_FILE])
    run_git(['commit', '-m', commit_msg])

    tout.info(f'Updated {HISTORY_FILE}')
    return True


# Note added to a commit whose change to the version numbers is left out
VERSION_NOTE = ("[pickman] Leave out the change to the version numbers, since "
                'this tree has its own')


def _tree_file(ref, path):
    """Read a file from a commit, keeping its contents exactly

    Args:
        ref (str): Commit to read from
        path (str): Path of the file within the tree

    Returns:
        str: Contents of the file
    """
    return command.output('git', 'show', f'{ref}:{path}')


def _rewrite_commit(chash, parent, text, msg):
    """Make a copy of a commit with a different Makefile

    Args:
        chash (str): Commit to copy
        parent (str): Parent for the copy
        text (str): Contents of the Makefile for the copy
        msg (str): Commit message for the copy

    Returns:
        str: Hash of the copy, which keeps the original's author
    """
    path = drift.VERSION_FILE
    blob = command.output('git', 'hash-object', '-w', '--stdin',
                          stdin_data=text).strip()
    entries = []
    for line in run_git(['ls-tree', chash]).splitlines():
        info, name = line.split('\t', 1)
        if name == path:
            line = f'{info.split()[0]} blob {blob}\t{path}'
        entries.append(line)
    tree = command.output('git', 'mktree',
                          stdin_data='\n'.join(entries) + '\n').strip()
    author, email, when = run_git(
        ['log', '-1', '--format=%an%x00%ae%x00%ad', '--date=raw',
         chash]).split('\0')
    env = dict(os.environ, GIT_AUTHOR_NAME=author, GIT_AUTHOR_EMAIL=email,
               GIT_AUTHOR_DATE=when)
    return command.output('git', 'commit-tree', tree, '-p', parent, '-F', '-',
                          stdin_data=msg, env=env).strip()


def keep_version(base, branch):
    """Keep this tree's version numbers in the commits on a branch

    This tree has its own version numbers, so an upstream commit which
    changes them, such as 'Prepare v2026.10', must leave them alone. Put the
    version lines from the base back into each commit on the branch, keeping
    the rest of the commit, and say so in the message of each commit whose
    change to them is left out. A commit left with no change is kept, empty.

    The commits are rewritten with git's plumbing rather than replayed, since
    a replay would conflict where two commits in a row change the version.

    Args:
        base (str): Commit the branch starts from, e.g. 'ci/master'
        branch (str): Branch to rewrite, which must not have uncommitted
            changes if it is checked out

    Returns:
        list of str: Subjects of the commits whose change is left out
    """
    path = drift.VERSION_FILE
    want = drift.version_lines(_tree_file(base, path))
    commits = run_git(['rev-list', '--reverse', f'{base}..{branch}']).split()
    parent = None
    prev = _tree_file(base, path)
    changed = []
    for chash in commits:
        text = _tree_file(chash, path)
        mine = drift.version_lines(text) != drift.version_lines(prev)
        prev = text
        if not mine and not parent:
            continue
        msg = command.output('git', 'log', '-1', '--format=%B', chash)
        if mine:
            changed.append(msg.splitlines()[0])
            msg = f'{msg.rstrip()}\n\n{VERSION_NOTE}\n'
        parent = _rewrite_commit(chash, parent or f'{chash}^',
                                 drift.keep_version(text, want), msg)
    if parent:
        if run_git(['rev-parse', '--abbrev-ref', 'HEAD']) == branch:
            run_git(['reset', '-q', '--keep', parent])
        else:
            run_git(['branch', '-f', branch, parent])
        tout.info(f'{branch}: left out the change to the version numbers '
                  f'in {len(changed)} commit(s)')
    return changed


def keep_version_ok(base, branch):
    """Keep this tree's version numbers on a branch, reporting any failure

    Args:
        base (str): Commit the branch starts from, e.g. 'ci/master'
        branch (str): Branch to rewrite

    Returns:
        bool: True on success, False if the branch cannot be rewritten
    """
    try:
        keep_version(base, branch)
        return True
    except command.CommandExc as exc:
        tout.error(f'{branch}: cannot leave out the change to the version '
                   f'numbers: {exc}')
        return False


def push_mr(args, branch_name, title, description):
    """Push branch and create merge request

    Args:
        args (Namespace): Parsed arguments with 'remote' and 'target'
        branch_name (str): Branch name to push
        title (str): MR title
        description (str): MR description

    Returns:
        str: URL of the merge request, or None on failure
    """
    return gitlab_api.push_and_create_mr(
        args.remote, branch_name, args.target, title, description
    )


def set_status(dbs, hashes, status):
    """Set the status of some commits

    Args:
        dbs (Database): Database instance
        hashes (list of str): Hashes of the upstream commits
        status (str): New status
    """
    for chash in hashes:
        dbs.commit_set_status(chash, status)
    dbs.commit()


def record_mr(dbs, source, branch_name, mr_url, hashes):
    """Record that some commits are applied, in a merge request

    A commit only counts as applied once it is in a merge request, so that
    one which never gets there is not lost. Each is linked to the merge
    request, so that it can be found if that is closed without merging.

    Args:
        dbs (Database): Database instance
        source (str): Source branch name
        branch_name (str): Branch holding the commits
        mr_url (str): URL of the merge request
        hashes (list of str): Hashes of the upstream commits
    """
    match = gitlab_api.RE_MR_IID.search(mr_url)
    mr_iid = int(match.group(1)) if match else None
    rec = dbs.mergereq_get(mr_iid) if mr_iid else None
    if mr_iid and not rec:
        dbs.mergereq_add(dbs.source_get_id(source), branch_name, mr_iid,
                         'open', mr_url,
                         datetime.now().isoformat(timespec='seconds'))
        rec = dbs.mergereq_get(mr_iid)
    set_status(dbs, hashes, 'applied')
    if rec:
        for chash in hashes:
            dbs.commit_set_mergereq(chash, rec[0])
        dbs.commit()


def record_unpushed(dbs, source, branch_name, hashes):
    """Record that some commits are picked but not in a merge request

    The push or the merge request fails, so the commits are listed with the
    parked conflicts, for 'pickman parked --retry' to take again.

    Args:
        dbs (Database): Database instance
        source (str): Source branch name
        branch_name (str): Branch holding the commits
        hashes (list of str): Hashes of the upstream commits
    """
    set_status(dbs, hashes, UNPUSHED)
    tout.error(f'{branch_name}: cannot push it or create its merge request '
               f'(see the error above), so its {len(hashes)} commit(s) are '
               f"recorded as '{UNPUSHED}'; use 'pickman parked {source} "
               "--retry' to try them again")


def _is_merge_in_progress():
    """Check if a git merge is currently in progress.

    Returns:
        bool: True if MERGE_HEAD exists (merge in progress), False otherwise
    """
    try:
        run_git(['rev-parse', '--verify', 'MERGE_HEAD'])
        return True
    except Exception:  # pylint: disable=broad-except
        return False


# git operations which leave a *_HEAD ref while unfinished, mapped to the
# command which abandons each one
IN_PROGRESS_OPS = {
    'CHERRY_PICK_HEAD': ['cherry-pick', '--abort'],
    'MERGE_HEAD': ['merge', '--abort'],
    'REVERT_HEAD': ['revert', '--abort'],
}


def _has_unresolved_conflict():
    """Check whether the working tree has an unresolved conflict

    The cherry-pick agent can return without finishing the job - for example
    if it is blocked partway through - leaving a cherry-pick, merge or revert
    in progress, or unmerged paths in the index.  The git state is the ground
    truth for this, whatever the agent reports.

    Return:
        bool: True if an operation is in progress or a path is unmerged
    """
    for ref in IN_PROGRESS_OPS:
        res = command.run_one('git', 'rev-parse', '--verify', '--quiet', ref,
                              capture=True, raise_on_error=False)
        if not res.return_code:
            return True
    return bool(run_git(['ls-files', '--unmerged']))


def _rebase_in_progress():
    """Check whether a rebase is in progress

    A rebase which stops, whether at a conflict or to let a commit be
    edited, leaves its state in a directory rather than in a *_HEAD ref

    Return:
        bool: True if a rebase is in progress
    """
    for name in ('rebase-merge', 'rebase-apply'):
        res = command.run_one('git', 'rev-parse', '--git-path', name,
                              capture=True, raise_on_error=False)
        path = res.stdout.strip()
        if not res.return_code and path and os.path.isdir(path):
            return True
    return False


def _abort_in_progress():
    """Abort any rebase, cherry-pick, merge or revert in progress

    This leaves the working tree clean, so that pickman can move off the
    branch.  Errors are ignored, since this is a best-effort cleanup.
    """
    # Abort the rebase first, since it may have stopped partway through a
    # pick, which must not be aborted on its own
    if _rebase_in_progress():
        try:
            run_git(['rebase', '--abort'])
        except Exception:  # pylint: disable=broad-except
            pass
    for ref, git_args in IN_PROGRESS_OPS.items():
        res = command.run_one('git', 'rev-parse', '--verify', '--quiet', ref,
                              capture=True, raise_on_error=False)
        if not res.return_code:
            try:
                run_git(git_args)
            except Exception:  # pylint: disable=broad-except
                pass


def _return_to(branch):
    """Abandon any unfinished git operation and check out a branch

    An agent can stop partway through a rebase, for example when it is
    blocked, leaving the index conflicted so that the checkout fails

    Args:
        branch (str): Branch to check out
    """
    tout.info(f'Returning to {branch}')
    _abort_in_progress()
    run_git(['checkout', branch])


def _subtree_run_update(name, tag):
    """Run update-subtree.sh to pull a subtree update.

    On failure, checks whether a merge is in progress (indicating
    conflicts). If so, returns SUBTREE_CONFLICT with the merge state
    intact so the caller can invoke the agent. Otherwise aborts any
    in-progress merge and returns SUBTREE_FAIL.

    Returns:
        int: SUBTREE_OK on success, SUBTREE_CONFLICT on merge conflicts,
            SUBTREE_FAIL on other failures
    """
    try:
        result = command.run_one(
            './tools/update-subtree.sh', 'pull', name, tag,
            capture=True, raise_on_error=False)
        if result.stdout:
            tout.info(result.stdout)
        if result.return_code:
            tout.error(f'Subtree update failed (exit code '
                        f'{result.return_code})')
            if result.stderr:
                tout.error(result.stderr)
            if _is_merge_in_progress():
                return SUBTREE_CONFLICT
            try:
                run_git(['merge', '--abort'])
            except Exception:  # pylint: disable=broad-except
                pass
            return SUBTREE_FAIL
    except Exception as exc:  # pylint: disable=broad-except
        tout.error(f'Subtree update failed: {exc}')
        return SUBTREE_FAIL

    return SUBTREE_OK


def _subtree_pull(name, tag):
    """Pull a subtree update, using the agent to resolve any conflicts

    Args:
        name (str): Subtree name ('dts', 'mbedtls', 'lwip')
        tag (str): Tag to pull (e.g. 'v6.15-dts')

    Returns:
        bool: True on success, False on failure
    """
    ret = _subtree_run_update(name, tag)
    if ret == SUBTREE_FAIL:
        return False
    if ret == SUBTREE_CONFLICT:
        # Resolve via reverse lookup of subtree path
        subtree_path = next(
            (p for p, n in SUBTREE_NAMES.items() if n == name), None)
        tout.info('Merge conflicts detected, invoking agent...')
        success, _ = agent.resolve_subtree_conflicts(
            name, tag, subtree_path)
        if not success:
            tout.error('Agent could not resolve subtree conflicts')
            try:
                run_git(['merge', '--abort'])
            except command.CommandExc:
                pass
            return False
    return True


def mr_subtree(merge_req):
    """Get the subtree update which an MR makes, if any

    Args:
        merge_req (PickmanMr): Merge request

    Returns:
        tuple: (name, tag) of the update, e.g. ('dts', 'v6.15-dts'), or
            None if the MR does not update a subtree
    """
    mat = RE_SUBTREE_MERGE.search(merge_req.title)
    if not mat:
        return None
    name = SUBTREE_NAMES.get(mat.group(2).strip())
    if not name:
        return None
    return name, mat.group(1)


def _recreate_subtree(remote, merge_req, target, subtree):
    """Pull a subtree update again, replacing the MR's branch

    A subtree update merges a squash commit which has the subtree's files at
    the top level. Rebasing drops the merge and replays the squash commit as
    it is, which puts those files over the top of U-Boot's, so it can never
    work. Instead, start the branch again from the target and pull the
    update onto it.

    Args:
        remote (str): Remote name
        merge_req (PickmanMr): MR which updates a subtree
        target (str): Target branch
        subtree (tuple): (name, tag) from mr_subtree()

    Returns:
        bool: True if the branch is recreated, ready to push
    """
    name, tag = subtree
    tout.info(f'MR !{merge_req.iid}: pulling subtree update {name} -> '
              f'{tag} again on {remote}/{target}')
    run_git(['checkout', '-B', merge_req.source_branch,
             f'{remote}/{target}'])
    return _subtree_pull(name, tag)


def _subtree_record(dbs, source, squash_hash, merge_hash):
    """Mark subtree commits as applied and advance the source position."""
    source_id = dbs.source_get_id(source)
    for commit_hash in [squash_hash, merge_hash]:
        if not dbs.commit_get(commit_hash):
            info = run_git(['log', '-1', '--format=%s|%an', commit_hash])
            parts = info.split('|', 1)
            subj = parts[0]
            auth = parts[1] if len(parts) > 1 else ''
            dbs.commit_add(commit_hash, source_id, subj, auth,
                           status='applied')
    dbs.commit()

    dbs.source_set(source, merge_hash)
    dbs.commit()
    tout.info(f"Advanced source '{source}' past subtree merge "
              f'{merge_hash[:12]}')


def apply_subtree_update(dbs, source, name, tag, merge_hash, remote,  # pylint: disable=too-many-arguments,too-many-locals
                         target, push=True):
    """Apply a subtree update on a branch and create a merge request

    Runs tools/update-subtree.sh to pull the subtree update on a new
    branch (cherry-<hash>) from the remote's target, then optionally pushes
    and creates a merge request to the target branch.

    Args:
        dbs (Database): Database instance
        source (str): Source branch name
        name (str): Subtree name ('dts', 'mbedtls', 'lwip')
        tag (str): Tag to pull (e.g. 'v6.15-dts')
        merge_hash (str): Hash of the subtree merge commit to advance past
        remote (str): Git remote name (e.g. 'ci')
        target (str): Target branch name (e.g. 'master')
        push (bool): Whether to push the result to the remote

    Returns:
        int: 0 on success, 1 on failure
    """
    tout.info(f'Applying subtree update: {name} -> {tag}')

    # Get the squash commit (second parent of the merge)
    parents = run_git(['rev-parse', f'{merge_hash}^@']).split()
    if len(parents) < 2:
        tout.error(f'Subtree merge {merge_hash[:12]} has no second parent')
        return 1
    squash_hash = parents[1]

    branch_name = f'cherry-{merge_hash[:11]}'

    # Start the branch afresh from the remote's target, since nothing keeps
    # the local target branch up to date
    try:
        run_git(['fetch', remote])
        run_git(['checkout', '-B', branch_name, f'{remote}/{target}'])
    except command.CommandExc:
        tout.error(f'Could not create {branch_name} from {remote}/{target}')
        return 1

    if not _subtree_pull(name, tag):
        return 1

    if push:
        # Title the MR after the merge, like a cherry-pick MR, so that it is
        # taken as one of pickman's and mr_subtree() can tell what it updates
        subject = run_git(['log', '-1', '--format=%s', merge_hash])
        title = f'[pickman] {subject}'
        mr_url = gitlab_api.push_and_create_mr(
            remote, branch_name, target, title)
        if not mr_url:
            tout.error(f'Failed to push/create MR for {branch_name}')
            return 1

    _subtree_record(dbs, source, squash_hash, merge_hash)

    # Link the commits to the MR, as for a cherry-pick
    if push:
        record_mr(dbs, source, branch_name, mr_url, [squash_hash, merge_hash])

    return 0


def _prepare_get_commits(dbs, source, remote, target, tip=None):
    """Get the next commits to apply, handling subtrees and skips.

    Fetch the next batch of commits from the source. If a subtree
    update is encountered, apply it and retry. If all commits in a
    merge are already processed, advance the source and retry.

    Args:
        dbs (Database): Database instance
        source (str): Source branch name
        remote (str): Git remote name (e.g. 'ci'), or None to skip
            subtree updates
        target (str): Target branch name (e.g. 'master')
        tip (str): Ref to stop at, or None for the tip of the source

    Returns:
        tuple: (NextCommitsInfo, return_code) where return_code is None
            on success, or an int (0 or 1) if there is nothing to do
    """
    while True:
        info, err = get_next_commits(dbs, source, tip)
        if err:
            tout.error(err)
            return None, 1

        if info.subtree_update:
            name, tag = info.subtree_update
            tout.info(f'Subtree update needed: {name} -> {tag}')
            if not remote:
                tout.error('Cannot apply subtree update without remote')
                return None, 1
            ret = apply_subtree_update(dbs, source, name, tag,
                                       info.advance_to, remote,
                                       target)
            if ret:
                return None, ret
            continue

        if not info.commits:
            if info.advance_to:
                dbs.source_set(source, info.advance_to)
                dbs.commit()
                tout.info(f"Advanced source '{source}' to "
                          f'{info.advance_to[:12]}')
                continue
            tout.info('No new commits to cherry-pick')
            return None, 0

        return info, None


def prepare_apply(dbs, source, branch, remote=None, target=None,  # pylint: disable=too-many-arguments,too-many-locals
                   info=None):
    """Prepare for applying commits from a source branch

    Get the next commits, set up the branch name and prints info about
    what will be applied. When a subtree update is encountered, apply it
    automatically and retry.

    Args:
        dbs (Database): Database instance
        source (str): Source branch name
        branch (str): Branch name to use, or None to auto-generate
        remote (str): Git remote name (e.g. 'ci'), or None to skip
            subtree updates
        target (str): Target branch name (e.g. 'master')
        info (NextCommitsInfo): Pre-fetched commit info from
            _prepare_get_commits(), or None to fetch it here

    Returns:
        tuple: (ApplyInfo, return_code) where ApplyInfo is set if there are
            commits to apply, or None with return_code indicating the result
            (0 for no commits, 1 for error)
    """
    if info is None:
        info, ret = _prepare_get_commits(dbs, source, remote, target)
        if ret is not None:
            return None, ret

    commits = info.commits

    # Save current branch to return to later
    original_branch = run_git(['rev-parse', '--abbrev-ref', 'HEAD'])

    # Generate branch name if not provided
    branch_name = branch
    if not branch_name:
        # Use first commit's short hash as part of branch name
        branch_name = f'cherry-{commits[0].chash}'

    # Delete branch if it already exists
    if run_git(['branch', '--list', branch_name]).strip():
        tout.info(f'Deleting existing branch {branch_name}')
        run_git(['branch', '-D', branch_name])

    if info.merge_found:
        tout.info(f'Applying next set from {source} ({len(commits)} commits):')
    else:
        tout.info(f'Applying remaining commits from {source} '
                  f'({len(commits)} commits, no merge found):')

    tout.info(f'  Branch: {branch_name}')
    for commit in commits:
        tout.info(f'  {commit.chash} {commit.subject}')
    tout.info('')

    return ApplyInfo(commits, branch_name, original_branch,
                     info.merge_found, info.advance_to), 0


# pylint: disable=too-many-arguments
def _applied_advance_source(dbs, source, commits, advance_to,
                            signal_commit):
    """Advance the source position after skipping already-applied commits.

    Chooses the new position from advance_to, signal_commit, or the
    last commit hash, in that priority order.
    """
    if advance_to is not None:
        new_hash = advance_to
    elif signal_commit:
        new_hash = signal_commit
    else:
        new_hash = commits[-1].hash

    dbs.source_set(source, new_hash)
    dbs.commit()
    tout.info(f"Updated source '{source}' to {new_hash[:12]}")


def _applied_create_skip_mr(args, source, commits, branch_name, conv_log):
    """Push a skip branch and create an MR recording the skip.

    Returns:
        int: 0 on success, 1 on failure
    """
    remote = args.remote
    target = args.target

    try:
        run_git(['checkout', '-b', branch_name, f'{remote}/{target}'])
    except Exception:  # pylint: disable=broad-except
        # Branch may already exist from failed attempt
        try:
            run_git(['checkout', branch_name])
        except Exception:  # pylint: disable=broad-except
            tout.error(f'Could not create/checkout branch {branch_name}')
            return 1

    title = f'{SKIPPED_TAG} [pickman] {commits[-1].subject}'
    summary = format_history(source, commits, branch_name)
    description = (f'{summary}\n\n'
                   f'**Status:** Commits already applied to {target} '
                   f'with different hashes.\n\n'
                   f'### Conversation log\n{conv_log}')

    mr_url = gitlab_api.push_and_create_mr(
        remote, branch_name, target, title, description
    )
    if not mr_url:
        return 1

    return 0


def handle_already_applied(dbs, source, commits, branch_name, conv_log, args,
                           signal_commit, advance_to=None):
    """Handle the case where commits are already applied to the target branch

    Creates an MR with [skip] prefix to record the attempt and updates the
    source position in the database.

    Args:
        dbs (Database): Database instance
        source (str): Source branch name
        commits (list): List of CommitInfo namedtuples
        branch_name (str): Branch name that was attempted
        conv_log (str): Conversation log from the agent
        args (Namespace): Parsed arguments with 'push', 'remote', 'target'
        signal_commit (str): Last commit hash from signal file
        advance_to (str): Hash to advance source to, or None to use last
            commit. If explicitly None (sub-merge batch), source is not
            advanced.

    Returns:
        int: 0 on success, 1 on failure
    """
    tout.info('Commits already applied to target branch - creating skip MR')

    for commit in commits:
        dbs.commit_set_status(commit.hash, 'skipped')
    dbs.commit()

    _applied_advance_source(dbs, source, commits, advance_to,
                            signal_commit)

    if args.push:
        return _applied_create_skip_mr(args, source, commits,
                                       branch_name, conv_log)

    return 0


# pylint: disable-next=too-many-arguments
def _apply_description(source, commits, branch_name, shared, port, conv_log,
                       missing):
    """Build the description of the merge request for a set of commits

    Args:
        source (str): Source branch name
        commits (list): List of CommitInfo namedtuples on the branch
        branch_name (str): Branch name for cherry-picks
        shared (dict): Files also touched by parked conflicts, from
            parked_overlap()
        port (extern.PortResult): Result of porting changes to separate
            projects
        conv_log (str): The agent's conversation output
        missing (list): CommitInfo namedtuples of the commits in the set which
            are not on the branch

    Returns:
        str: Description
    """
    summary = format_history(source, commits, branch_name)
    note = missing_note(missing) + parked_overlap_note(shared)
    ext_note = ''
    if port.urls:
        ext_note = 'Changes to separate projects:\n'
        for url in port.urls:
            needs = port.waiting.get(url)
            ext_note += f'- {url}'
            if needs:
                names = ' and '.join(needs)
                ext_note += (f' (draft: needs a release of {names} '
                             'with these changes)')
            ext_note += '\n'
        ext_note += '\n'
    note += split_note(BRANCH_MASTER, branch_name)
    return (f'{summary}\n\n{ext_note}{note}\n'
            f'### Conversation log\n{conv_log}')


def execute_apply(dbs, source, commits, branch_name, args, advance_to=None):  # pylint: disable=too-many-locals,too-many-branches
    """Execute the apply operation: run agent, update database, push MR

    Args:
        dbs (Database): Database instance
        source (str): Source branch name
        commits (list): List of CommitInfo namedtuples
        branch_name (str): Branch name for cherry-picks
        args (Namespace): Parsed arguments with 'push', 'remote', 'target'
        advance_to (str): Hash to advance source to after success, or None
            to skip source advancement (sub-merge batch)

    Returns:
        tuple: (ret, picked, conv_log) where ret is 0 on success, 1 on
            failure, and picked is a list of the CommitInfo namedtuples on the
            branch, empty if there is no branch to push
    """
    # A change to a tool which has moved out of the tree has to go to its own
    # project, so stop before recording anything if pickman does not know
    # where that is
    missing = extern.find_unconfigured(commits)
    if missing:
        for name in missing:
            tout.error(f'{name} is maintained as a separate project, but '
                       f'{gitlab_api.CONFIG_FILE} has no [external:{name}] '
                       'section (see the README)')
        return 1, [], ''

    # Likewise, stop if pickman cannot open a pull request in one of them
    if args.push:
        problems = extern.check_commits(commits)
        for problem in problems:
            tout.error(problem)
        if problems:
            return 1, [], ''

    # Check for already applied commits before proceeding
    applied_map = build_applied_map(commits)

    # Add all commits to database with 'pending' status (agent updates later)
    source_id = dbs.source_get_id(source)

    # A parked conflict's change is missing from the tree, so a commit which
    # touches the same file may be adjusting work which is not there.  Say so
    # rather than apply it blind
    shared = parked_overlap(status_parked(dbs, source_id), commits)
    if shared:
        tout.warning(f'{len(shared)} file(s) here are also touched by parked '
                     'conflicts, whose change is missing from the tree:')
        for path in sorted(shared)[:5]:
            owners = ', '.join(chash[:11] for chash, _ in shared[path])
            tout.warning(f'  {path} (parked: {owners})')
        if len(shared) > 5:
            tout.warning(f'  ... and {len(shared) - 5} more')
    for commit in commits:
        dbs.commit_add(commit.hash, source_id, commit.subject, commit.author,
                       status='pending')
    dbs.commit()

    # Changes to tools which are maintained as separate projects go to those
    # projects, as pull requests
    port = extern.port_commits(commits, branch_name, source, args.push)
    if not port.ok:
        set_status(dbs, [c.hash for c in commits], 'conflict')
        return 1, [], ''
    if not port.tree_needed:
        tout.info('All changes are in separate projects, so there is nothing '
                  'to cherry-pick here')
        for commit in commits:
            dbs.commit_set_status(commit.hash, 'applied')
        if advance_to is not None:
            dbs.source_set(source, advance_to)
        dbs.commit()
        return 0, [], ''

    # Convert CommitInfo to AgentCommit format expected by agent
    agent_commits = [AgentCommit(c.hash, c.chash, c.subject,
                                 applied_map.get(c.hash)) for c in commits]
    success, conv_log = agent.cherry_pick_commits(
        agent_commits, source, branch_name, external_paths=port.paths,
        split_config=uses_split_config(BRANCH_MASTER))

    # Check for signal file from agent
    signal_status, signal_commit = agent.read_signal_file()
    if signal_status == agent.SIGNAL_APPLIED:
        ret = handle_already_applied(dbs, source, commits, branch_name,
                                     conv_log, args, signal_commit,
                                     advance_to)
        return ret, [], conv_log

    # Verify the branch actually exists - agent may have aborted and deleted it
    if success:
        try:
            exists = run_git(['branch', '--list', branch_name]).strip()
        except Exception:  # pylint: disable=broad-except
            exists = ''
        if not exists:
            tout.warning(f'Branch {branch_name} does not exist - '
                         'agent may have aborted')
            success = False

    # The agent may report success while leaving a conflict unresolved, for
    # example if it was blocked partway through.  Pushing that branch or
    # committing history on top of it would be wrong, and the later checkout
    # back to the original branch would fail, so trust the git state over the
    # agent: abandon the set and get back to a clean tree
    if success and _has_unresolved_conflict():
        tout.warning(f'Branch {branch_name} has unresolved conflicts - '
                     'agent did not finish; abandoning this set')
        _abort_in_progress()
        success = False

    # This tree has its own version numbers, so never take upstream's
    success = success and keep_version_ok(BRANCH_MASTER, branch_name)

    # Only the commits which are really on the branch go in the merge request
    missing = (find_missing(commits, branch_name, applied_map, port.paths)
               if success else [])
    picked = [c for c in commits if c not in missing] if success else []
    report_missing(branch_name, commits, missing)

    ret = 0 if picked else 1
    if missing or not picked:
        set_status(dbs, [c.hash for c in commits if c not in picked],
                   'conflict')

    if picked:
        # Push and create MR if requested
        if args.push:
            title = f'[pickman] {picked[-1].subject}'
            description = _apply_description(source, picked, branch_name,
                                             shared, port, conv_log, missing)
            mr_url = push_mr(args, branch_name, title, description)
            hashes = [c.hash for c in picked]
            if mr_url:
                record_mr(dbs, source, branch_name, mr_url, hashes)
            else:
                record_unpushed(dbs, source, branch_name, hashes)
                ret = 1
        else:
            tout.info(f'{branch_name} is not pushed, so its commits stay '
                      f'pending and {source} stays where it is. Once the '
                      f"branch is in a merge request, use 'pickman "
                      f"commit-source {source} {commits[-1].chash}' to move "
                      'on')

    # Move on once the set is in a merge request, or recorded as unpushed so
    # that it is not lost. Running the agent again each time a push fails
    # would not help
    if picked and args.push and advance_to is not None:
        dbs.source_set(source, advance_to)
        dbs.commit()

    return ret, picked, conv_log


def do_apply(args, dbs, info=None):
    """Apply the next set of commits using Claude agent

    Args:
        args (Namespace): Parsed arguments with 'source' and 'branch' attributes
        dbs (Database): Database instance
        info (NextCommitsInfo): Pre-fetched commit info from
            _prepare_get_commits(), or None to fetch during prepare

    Returns:
        int: 0 on success, 1 on failure
    """
    source = args.source
    info, ret = prepare_apply(dbs, source, args.branch, args.remote,
                              args.target, info=info)
    if not info:
        return ret

    commits = info.commits
    branch_name = info.branch_name
    original_branch = info.original_branch

    ret, picked, conv_log = execute_apply(dbs, source, commits,
                                          branch_name, args,
                                          info.advance_to)

    # Write history file if successful
    if picked and not write_history(source, picked, branch_name, conv_log):
        ret = 1

    # Return to original branch
    current_branch = run_git(['rev-parse', '--abbrev-ref', 'HEAD'])
    if current_branch != original_branch:
        tout.info(f'Returning to {original_branch}')
        run_git(['checkout', original_branch])

    return ret


def do_pick(args, dbs):  # pylint: disable=unused-argument,too-many-locals
    """Cherry-pick commits ad-hoc using Claude agent

    This allows cherry-picking a commit range or merge commit children without
    tracking in the database. Useful for one-off cherry-picks.

    Args:
        args (Namespace): Parsed arguments with 'commits', 'branch', etc.
        dbs (Database): Database instance (unused for ad-hoc picks)

    Returns:
        int: 0 on success, 1 on failure
    """
    commit_spec = args.commits

    # Get commits to cherry-pick
    commits, err = get_commits_for_pick(commit_spec)
    if err:
        tout.error(err)
        return 1

    if not commits:
        tout.info('No commits to cherry-pick')
        return 0

    # Save current branch to return to later
    original_branch = run_git(['rev-parse', '--abbrev-ref', 'HEAD'])

    # Generate branch name if not provided
    branch_name = args.branch
    if not branch_name:
        branch_name = f'pick-{commits[0].chash}'

    # Delete branch if it already exists
    if run_git(['branch', '--list', branch_name]).strip():
        tout.info(f'Deleting existing branch {branch_name}')
        run_git(['branch', '-D', branch_name])

    tout.info(f'Cherry-picking {len(commits)} commit(s):')
    tout.info(f'  Branch: {branch_name}')
    for commit in commits:
        tout.info(f'  {commit.chash} {commit.subject}')
    tout.info('')

    # Convert CommitInfo to AgentCommit format (no applied_as for ad-hoc)
    agent_commits = [AgentCommit(c.hash, c.chash, c.subject, None)
                     for c in commits]

    # Run the agent to cherry-pick
    success, conv_log = agent.cherry_pick_commits(
        agent_commits, 'ad-hoc', branch_name,
        split_config=uses_split_config(BRANCH_MASTER))

    # Verify the branch actually exists - agent may have aborted and deleted it
    if success:
        try:
            exists = run_git(['branch', '--list', branch_name]).strip()
        except Exception:  # pylint: disable=broad-except
            exists = ''
        if not exists:
            tout.warning(f'Branch {branch_name} does not exist - '
                         'agent may have aborted')
            success = False
    success = success and keep_version_ok(BRANCH_MASTER, branch_name)

    ret = 0 if success else 1

    if success and args.push:
        title = f'[pick] {commits[-1].subject}'
        commit_list = '\n'.join(f'- {c.chash} {c.subject}' for c in commits)
        note = split_note(BRANCH_MASTER, branch_name)
        description = (f'Ad-hoc cherry-pick of {len(commits)} commit(s)\n\n'
                       f'### Commits\n{commit_list}\n\n{note}'
                       f'### Conversation log\n{conv_log}')
        if not push_mr(args, branch_name, title, description):
            ret = 1
    elif success:
        tout.info(f'Commits cherry-picked to branch {branch_name}')

    # Return to original branch
    current_branch = run_git(['rev-parse', '--abbrev-ref', 'HEAD'])
    if current_branch != original_branch:
        tout.info(f'Returning to {original_branch}')
        run_git(['checkout', original_branch])

    return ret


def do_push_branch(args, dbs):  # pylint: disable=unused-argument
    """Push a branch using the GitLab API token for authentication

    This allows pushing as the token owner (e.g., a bot account) rather than
    using the user's configured git credentials. Useful for ensuring all
    pickman commits come from the same account.

    Args:
        args (Namespace): Parsed arguments with 'remote', 'branch', 'force',
            'run_ci'
        dbs (Database): Database instance

    Returns:
        int: 0 on success, 1 on failure
    """
    skip_ci = not args.run_ci
    try:
        gitlab_api.push_branch(args.remote, args.branch, args.force,
                               skip_ci=skip_ci)
    except command.CommandExc:
        return 1
    return 0


def do_commit_source(args, dbs):
    """Update the database with the last cherry-picked commit

    Args:
        args (Namespace): Parsed arguments with 'source' and 'commit' attributes
        dbs (Database): Database instance

    Returns:
        int: 0 on success, 1 on failure
    """
    source = args.source
    commit = args.commit

    # Resolve the commit to a full hash
    try:
        full_hash = run_git(['rev-parse', commit])
    except Exception:  # pylint: disable=broad-except
        tout.error(f"Could not resolve commit '{commit}'")
        return 1

    old_commit = dbs.source_get(source)
    if not old_commit:
        tout.error(f"Source '{source}' not found in database")
        return 1

    dbs.source_set(source, full_hash)
    dbs.commit()

    short_old = old_commit[:12]
    short_new = full_hash[:12]
    tout.info(f"Updated '{source}': {short_old} -> {short_new}")

    return 0


def do_switch_source(args, dbs):
    """Copy a tracked source's position to a new source branch

    Used when upstream renames or pivots the branch being tracked (e.g.
    after a release the integration moves from us/next to us/master). The
    new source is seeded with the old source's last cherry-picked commit
    so subsequent next-set/apply commands resume from the same point.

    Args:
        args (Namespace): Parsed arguments with 'old_source', 'new_source',
            'at' and 'force' attributes
        dbs (Database): Database instance

    Returns:
        int: 0 on success, 1 on failure
    """
    old_source = args.old_source
    new_source = args.new_source

    last_commit = dbs.source_get(old_source)
    if not last_commit:
        tout.error(f"Source '{old_source}' not found in database")
        return 1

    if args.at:
        try:
            seed = gitutil.get_hash(args.at)
        except Exception:  # pylint: disable=broad-except
            tout.error(f"Could not resolve commit '{args.at}'")
            return 1
    else:
        seed = last_commit

    if not gitutil.ref_exists(new_source):
        tout.error(f"New source '{new_source}' is not a valid git ref")
        return 1

    if not gitutil.is_ancestor(seed, new_source):
        tout.error(
            f"Commit {seed[:12]} is not reachable from '{new_source}'; "
            "cherry-picking from it would re-apply commits. Use --at to "
            "pick a different start point.")
        return 1

    existing = dbs.source_get(new_source)
    if existing and not args.force:
        tout.error(
            f"Source '{new_source}' already tracked at {existing[:12]}; "
            "use --force to overwrite")
        return 1

    dbs.source_set(new_source, seed)
    dbs.commit()

    tout.info(
        f"Switched source: '{old_source}' -> '{new_source}' at {seed[:12]}")
    if existing:
        tout.info(
            f"  (previous '{new_source}' position {existing[:12]} "
            "overwritten)")
    tout.info(
        f"Old source '{old_source}' kept at {last_commit[:12]}; remove "
        "manually if no longer needed.")

    return 0


def _rewind_fetch_merges(current, count):
    """Fetch first-parent merges and find target index.

    Returns:
        tuple: (merges, target_idx) where merges is a list of
            (hash, short_hash, subject) tuples, or None on error
    """
    try:
        out = run_git([
            'log', '--first-parent', '--merges', '--format=%H|%h|%s',
            f'-{count + 1}', current
        ])
    except Exception:  # pylint: disable=broad-except
        tout.error(f'Could not read merge history for {current[:12]}')
        return None

    if not out:
        tout.error('No merges found in history')
        return None

    merges = []
    for line in out.strip().split('\n'):
        if not line:
            continue
        parts = line.split('|', 2)
        merges.append((parts[0], parts[1],
                        parts[2] if len(parts) > 2 else ''))

    if len(merges) < 2:
        tout.error(f'Not enough merges to rewind by {count}')
        return None

    target_idx = min(count, len(merges) - 1)
    return merges, target_idx


def _rewind_get_range_commits(dbs, target_hash, current):
    """Get commits in range and filter to those in database.

    Returns:
        tuple: (range_hashes_str, db_commits_list) or None on error
    """
    try:
        range_hashes = run_git([
            'rev-list', f'{target_hash}..{current}'
        ])
    except Exception:  # pylint: disable=broad-except
        tout.error(f'Could not list commits in range '
                   f'{target_hash[:12]}..{current[:12]}')
        return None

    db_commits = []
    if range_hashes:
        for chash in range_hashes.strip().split('\n'):
            if chash and dbs.commit_get(chash):
                db_commits.append(chash)

    return range_hashes, db_commits


def _rewind_find_branches(range_hashes, remote):
    """Find cherry-pick branches matching commits in the range.

    Returns:
        list: Branch names (without remote prefix) that match
    """
    if not range_hashes:
        return []

    hash_set = set(range_hashes.strip().split('\n'))
    try:
        branch_out = run_git(
            ['branch', '-r', '--list', f'{remote}/cherry-*'])
    except Exception:  # pylint: disable=broad-except
        branch_out = ''

    mr_branches = []
    remote_prefix = f'{remote}/'
    for line in branch_out.strip().split('\n'):
        branch = line.strip()
        if not branch:
            continue
        # Branch is like 'ci/cherry-abc1234'; extract the hash part
        short = branch.removeprefix(f'{remote_prefix}cherry-')
        # Check if any commit in the range starts with this hash
        for chash in hash_set:
            if chash.startswith(short):
                mr_branches.append(
                    branch.removeprefix(remote_prefix))
                break

    return mr_branches


def _rewind_find_mrs(mr_branches, remote):
    """Look up MR details for matching branches.

    Returns:
        list: PickmanMr objects whose source_branch matches
    """
    if not mr_branches:
        return []

    matched_mrs = []
    mrs = gitlab_api.get_open_pickman_mrs(remote)
    if mrs:
        branch_set = set(mr_branches)
        for merge_req in mrs:
            if merge_req.source_branch in branch_set:
                matched_mrs.append(merge_req)

    return matched_mrs


def _rewind_show_summary(source, current, merges, target_idx,
                         db_commits, matched_mrs, mr_branches,
                         force):
    """Display rewind summary."""
    current_short = current[:12]
    target_chash = merges[target_idx][1]
    target_subject = merges[target_idx][2]

    prefix = '' if force else '[dry run] '
    tout.info(f"{prefix}Rewind '{source}': "
              f'{current_short} -> {target_chash}')
    tout.info(f'  Target: {target_chash} {target_subject}')
    tout.info('  Merges being rewound:')
    for i in range(target_idx):
        tout.info(f'    {merges[i][1]} {merges[i][2]}')
    tout.info(f'  Commits to delete from database: {len(db_commits)}')

    if matched_mrs:
        tout.info('  MRs to delete on GitLab:')
        for merge_req in matched_mrs:
            tout.info(f'    !{merge_req.iid}: {merge_req.title}')
            tout.info(f'      {merge_req.web_url}')
    elif mr_branches:
        tout.info('  Branches to check for MRs:')
        for branch in mr_branches:
            tout.info(f'    {branch}')


def do_rewind(args, dbs):
    """Rewind the source position back by N merges

    By default performs a dry run, showing what would happen. Use --force
    to actually execute the rewind.

    Walks back N merges on the first-parent chain from the current source
    position, deletes the commits in that range from the database, and
    resets the source to the earlier position.

    Args:
        args (Namespace): Parsed arguments with 'source', 'count', 'force'
        dbs (Database): Database instance

    Returns:
        int: 0 on success, 1 on failure
    """
    source = args.source
    count = args.count
    force = args.force

    current = dbs.source_get(source)
    if not current:
        tout.error(f"Source '{source}' not found in database")
        return 1

    result = _rewind_fetch_merges(current, count)
    if not result:
        return 1
    merges, target_idx = result
    target_hash = merges[target_idx][0]

    result = _rewind_get_range_commits(dbs, target_hash, current)
    if not result:
        return 1
    range_hashes, db_commits = result

    mr_branches = _rewind_find_branches(range_hashes, args.remote)
    matched_mrs = _rewind_find_mrs(mr_branches, args.remote)

    _rewind_show_summary(source, current, merges, target_idx,
                         db_commits, matched_mrs, mr_branches, force)

    if not force:
        tout.info('Use --force to execute this rewind')
        return 0

    for chash in db_commits:
        dbs.commit_delete(chash)

    dbs.source_set(source, target_hash)
    dbs.commit()

    tout.info(f'  Deleted {len(db_commits)} commit(s) from database')

    return 0


# pylint: disable=too-many-locals,too-many-branches,too-many-statements
def process_single_mr(remote, merge_req, dbs, target, fixing=False):
    """Process review comments on a single MR

    Args:
        remote (str): Remote name
        merge_req (PickmanMr): MR object from get_open_pickman_mrs()
        dbs (Database): Database instance for tracking processed comments
        target (str): Target branch for rebase operations
        fixing (bool): True if pipeline failures are fixed after this

    Returns:
        int: 1 if MR was processed, 0 otherwise
    """
    mr_iid = merge_req.iid
    comments = gitlab_api.get_mr_comments(remote, mr_iid)
    if comments is None:
        comments = []

    # Filter to unresolved comments that haven't been processed
    unresolved = []
    for com in comments:
        if com.resolved:
            continue
        if dbs.comment_is_processed(mr_iid, com.id):
            continue
        unresolved.append(com)

    # Check for unskip comments first (takes precedence)
    handled, unresolved = handle_unskip_comments(
        remote, mr_iid, merge_req.title, unresolved, dbs)
    processed = 1 if handled else 0

    # Check for skip comments
    if handle_skip_comments(remote, mr_iid, merge_req.title, unresolved, dbs):
        return processed + 1

    # If MR is currently skipped, don't process rebases or other comments
    if SKIPPED_TAG in merge_req.title:
        return processed

    # Rebase when there are conflicts, or when the agent is changing the
    # branch anyway. A branch which is only behind its target is left to
    # _rebase_without_agent()
    needs_rebase = merge_req.has_conflicts or (
        bool(unresolved) and merge_req.needs_rebase)

    # Being behind, or a conflict only in the history, needs no agent
    if not unresolved and (merge_req.needs_rebase or merge_req.has_conflicts):
        done = _rebase_without_agent(remote, merge_req, dbs, target,
                                     fixing=fixing)
        if done is not None:
            processed += done
            needs_rebase = False

    # Skip if there are no comments and no conflicts
    if not unresolved and not needs_rebase:
        return processed

    tout.info('')
    if needs_rebase:
        if merge_req.has_conflicts:
            tout.info(f"MR !{mr_iid} has merge conflicts - rebasing...")
        else:
            tout.info(f"MR !{mr_iid} needs rebase...")
    if unresolved:
        tout.info(f"MR !{mr_iid} has {len(unresolved)} new comment(s):")
        for comment in unresolved:
            tout.info(f'  [{comment.author}]: {comment.body[:80]}...')

    # The agent cannot rebase a subtree update, so pull it again instead
    subtree = mr_subtree(merge_req) if needs_rebase else None
    if subtree:
        if not _recreate_subtree(remote, merge_req, target, subtree):
            tout.error(f'Failed to update the subtree for MR !{mr_iid}')
            return processed + 1
        if not unresolved:
            try:
                _push_new_version(remote, mr_iid, merge_req.source_branch)
            except command.CommandExc:
                _push_failed(remote, mr_iid, 'the subtree update')
            return processed + 1
        needs_rebase = False
    else:
        checkout_mr_branch(remote, merge_req.source_branch)

    # Run agent to handle comments and/or rebase
    success, conversation_log = agent.handle_mr_comments(
        mr_iid,
        merge_req.source_branch,
        unresolved,
        remote,
        target,
        needs_rebase=needs_rebase,
        has_conflicts=merge_req.has_conflicts and needs_rebase,
        mr_description=merge_req.description,
    )

    if success:
        # Mark comments as processed
        for comment in unresolved:
            dbs.comment_mark_processed(mr_iid, comment.id)
        dbs.commit()

        # Update MR description with comments and conversation log
        old_desc = merge_req.description
        comment_summary = '\n'.join(
            f"- [{c.author}]: {c.body}"
            for c in unresolved
        )
        new_desc = (f"{old_desc}\n\n### Review response\n\n"
                    f"**Comments addressed:**\n{comment_summary}\n\n"
                    f"**Response:**\n{conversation_log}")
        gitlab_api.update_mr_desc(remote, mr_iid, new_desc)

        # Update .pickman-history
        update_history(merge_req.source_branch,
                                   unresolved, conversation_log)

        # Push the changes along with the history, and run CI if needed
        try:
            ci_note = _push_review(remote, merge_req, dbs, target,
                                   not unresolved)
            if ci_note:
                gitlab_api.reply_to_mr(remote, mr_iid, ci_note.strip())
        except command.CommandExc:
            _push_failed(remote, mr_iid, 'the review changes')

        tout.info(f'Updated MR !{mr_iid} description and history')
    else:
        tout.error(f"Failed to handle comments for MR !{mr_iid}")
        # Don't leave a half-done rebase for the next MR to trip over
        _abort_in_progress()

    return processed + 1


def process_mr_reviews(remote, mrs, dbs, target='master', fixing=False):
    """Process review comments on open MRs

    Checks each MR for unresolved comments and uses Claude agent to address
    them. Updates MR description and .pickman-history with conversation log.

    Args:
        remote (str): Remote name
        mrs (list): List of MR dicts from get_open_pickman_mrs()
        dbs (Database): Database instance for tracking processed comments
        target (str): Target branch for rebase operations
        fixing (bool): True if pipeline failures are fixed after this

    Returns:
        int: Number of MRs with comments processed
    """
    # Save current branch to restore later
    original_branch = run_git(['rev-parse', '--abbrev-ref', 'HEAD'])

    # Fetch to get latest remote state (needed for rebase)
    tout.info(f'Fetching {remote}...')
    run_git(['fetch', remote])

    processed = 0
    for merge_req in mrs:
        processed += process_single_mr(remote, merge_req, dbs, target,
                                       fixing)

    # Restore original branch
    if processed:
        _return_to(original_branch)

    return processed


def run_git_union(args):
    """Run git, keeping history entries from both sides of any merge

    Entries are only ever added to the history file. A branch's own entry is
    committed after the branch is pushed, so it is still there when the
    branch is rebased, by which time the target has gained entries of its
    own. Git cannot merge these, since both add at the end of the file, so
    use the union merge driver for the file, which keeps the lines from both
    sides. The diff3 conflict style stops git trimming the lines which the
    two sides have in common, such as the '---' ending each entry, so each
    entry stays whole.

    Args:
        args (list of str): Arguments for git

    Returns:
        str: Output from git

    Raises:
        command.CommandExc: If git fails
    """
    fd, attrs = tempfile.mkstemp(prefix='pickman-attrs.')
    os.close(fd)
    try:
        tools.write_file(attrs, f'{HISTORY_FILE} merge=union\n',
                         binary=False)
        return run_git(['-c', f'core.attributesFile={attrs}', '-c',
                        'merge.conflictStyle=diff3'] + args)
    finally:
        os.remove(attrs)


def checkout_mr_branch(remote, branch):
    """Check out an MR branch, ready for an agent to work on it

    The agents are asked to check out the branch themselves, but one which
    finds nothing to change may not do so, and pickman then pushes and
    records history on whatever HEAD holds. Check the branch out first, so
    HEAD holds it whatever the agent does.

    The local branch can also be out of date. Someone may push to the MR,
    e.g. to fix it by hand, and a fix pushed from the agent's own branch
    leaves the local one behind too. Pushing the local branch would then
    throw that work away. So when the remote branch has commits which the
    local one lacks, start again from the remote branch. Local commits which
    only change the history file are carried over, since the record of a
    cherry-pick is committed after the branch is pushed. Any others are
    superseded by the remote branch, e.g. they are from before it was
    rebased, so they are dropped.

    Args:
        remote (str): Remote name, already fetched
        branch (str): Branch name
    """
    upstream = f'{remote}/{branch}'
    try:
        run_git(['rev-parse', '--verify', '--quiet',
                 f'refs/remotes/{upstream}'])
    except command.CommandExc:
        run_git(['checkout', branch])
        return
    try:
        behind = run_git(['rev-list', f'refs/heads/{branch}..{upstream}'])
    except command.CommandExc:
        # There is no local branch yet
        run_git(['checkout', '-B', branch, upstream])
        return
    if not behind:
        run_git(['checkout', branch])
        return

    ahead = run_git(['rev-list', '--reverse',
                     f'{upstream}..refs/heads/{branch}']).split()
    keep = [commit for commit in ahead
            if run_git(['diff-tree', '--no-commit-id', '--name-only', '-r',
                        commit]).split() == [HISTORY_FILE]]
    tout.info(f'{branch}: updating to {upstream}, which has commits the '
              'local branch lacks')
    if len(keep) < len(ahead):
        tout.warning(f'{branch}: dropping {len(ahead) - len(keep)} local '
                     f'commit(s) which {upstream} supersedes')
    run_git(['checkout', '-B', branch, upstream])
    for commit in keep:
        try:
            run_git_union(['cherry-pick', commit])
        except command.CommandExc:
            tout.warning(f'{branch}: cannot carry over history commit '
                         f'{commit[:12]}')
            _abort_in_progress()


def _push_failed(remote, mr_iid, what):
    """Say on an MR that pickman cannot push its branch

    The error itself goes only to the log, since the push URL in it may hold
    the API token.

    Args:
        remote (str): Remote name
        mr_iid (int): Merge request IID
        what (str): What cannot be pushed, e.g. 'the pipeline fix'
    """
    tout.error(f'MR !{mr_iid}: cannot push {what}')
    gitlab_api.reply_to_mr(
        remote, mr_iid,
        f'Cannot push {what} to the branch. Please check the branch; '
        "pickman's log has the error.")


def rebase_onto(upstream):
    """Rebase the current branch, keeping history entries from both sides

    See run_git_union() for how the entries are kept.

    Args:
        upstream (str): Branch to rebase onto, e.g. 'ci/master'

    Returns:
        tuple:
            bool: True if the rebase succeeded; if not, it is aborted
            list of str: Files with conflicts, if any
    """
    try:
        run_git_union(['rebase', upstream])
        return True, []
    except command.CommandExc:
        conflicts = run_git(['diff', '--name-only',
                             '--diff-filter=U']).split()
        try:
            run_git(['rebase', '--abort'])
        except command.CommandExc:
            pass
        return False, conflicts


def history_only_conflict(upstream, ref):
    """Check whether a branch conflicts with its target only in the history

    GitLab does not use the union merge driver, so it sees a conflict
    whenever the target gains a history entry after the branch adds its own.
    Such a conflict needs no help to resolve.

    Args:
        upstream (str): Target to merge into, e.g. 'ci/master'
        ref (str): Branch to merge

    Returns:
        bool: True if the two merge cleanly once history entries from both
            sides are kept
    """
    try:
        run_git_union(['merge-tree', '--write-tree', '--no-messages',
                       upstream, ref])
    except command.CommandExc:
        return False
    return True


# Pipeline statuses which mean that the pipeline has yet to finish
PIPELINE_BUSY = ('created', 'waiting_for_resource', 'preparing', 'pending',
                 'running')

# How the pipeline fix records a failure which the series is not to blame for
PFIX_NOT_SERIES = ('shared', 'lab')


def _last_pipeline(remote, merge_req, dbs):
    """Find the last pipeline which ran for an MR, and whether it is good

    A pipeline is good if it passes, or fails only where the pipeline fix
    finds that the series is not to blame.

    Args:
        remote (str): Remote name
        merge_req (PickmanMr): Merge request
        dbs (Database): Database instance, for how a failure was handled

    Returns:
        tuple: (pipeline_id, status, fix, good), where pipeline_id and status
            are None if no pipeline has run, fix is how the pipeline fix
            handled a failed pipeline, or None, and good says why the
            pipeline is good, or is None if it is not
    """
    pipeline_id, status = (gitlab_api.get_last_pipeline(remote, merge_req.iid)
                           or (None, None))
    fix = (dbs.pfix_status(merge_req.iid, pipeline_id)
           if status == 'failed' else None)
    if status == 'success':
        good = f'Pipeline {pipeline_id} passed'
    elif fix in PFIX_NOT_SERIES:
        good = (f'Pipeline {pipeline_id} failed only in jobs which fail in '
                f'other merge requests too, or in the lab')
    else:
        good = None
    return pipeline_id, status, fix, good


def patch_ids(base, tip):
    """Get the patch ID of each commit in a range, leaving out the history

    The history is left out, since a rebase changes the context of the
    entry which a branch adds to it.

    Args:
        base (str): Commit to start after
        tip (str): Last commit

    Returns:
        dict: Patch ID -> commit hash, newest commit first; a merge or a
            commit which changes only the history has none
    """
    patch = command.output('git', 'log', '-p', '--no-merges', f'{base}..{tip}',
                           '--', '.', f':!{HISTORY_FILE}')
    ids = command.output('git', 'patch-id', '--stable', stdin_data=patch)
    return dict(line.split() for line in ids.splitlines())


def changed_commits(old, new, upstream):
    """Find the commits whose change is not the same after a rebase

    Args:
        old (str): Branch before the rebase
        new (str): Branch after it
        upstream (str): Branch which it is rebased onto

    Returns:
        list of str: Subjects of the changed commits, oldest first
    """
    before = patch_ids(run_git(['merge-base', old, upstream]), old)
    changed = [commit for pid, commit in patch_ids(upstream, new).items()
               if pid not in before]
    return [run_git(['log', '-1', '--format=%s', commit])
            for commit in reversed(changed)]


def _push_review(remote, merge_req, dbs, target, rebase_only):
    """Push the agent's changes to a branch, running CI on them if needed

    Changes for review comments need a pipeline. A rebase alone does not,
    once the pipeline is good, since running it each time the target moves
    would use a lot of CI time. Instead, the commits which the agent changes
    in resolving conflicts are listed on the MR, so that a pipeline can be
    started by hand before merging if they need one.

    Args:
        remote (str): Remote name
        merge_req (PickmanMr): Merge request
        dbs (Database): Database instance
        target (str): Target branch, which the agent may have rebased onto
        rebase_only (bool): True if the agent only rebased the branch

    Returns:
        str: Note for the MR about the pipeline, or ''

    Raises:
        command.CommandExc: if the push fails
    """
    good = _last_pipeline(remote, merge_req, dbs)[3] if rebase_only else None
    if not good:
        return _push_with_ci(remote, merge_req, dbs)
    branch = merge_req.source_branch
    changed = changed_commits(f'{remote}/{branch}', 'HEAD',
                              f'{remote}/{target}')
    gitlab_api.push_branch(remote, branch, force=True, skip_ci=True)
    tout.info(f'MR !{merge_req.iid}: {good}, so it is not run again')
    note = f'{good}, so it is not run again after this rebase.'
    if changed:
        note += ('\n\nResolving the conflicts changes these commits, so the '
                 'pipeline has not tested them as they now are; please start '
                 'one if they need it before merging:\n' +
                 '\n'.join(f'- {subject}' for subject in changed))
    return note


# pylint: disable-next=too-many-return-statements
def _rebase_without_agent(remote, merge_req, dbs, target, *, fixing):
    """Rebase a branch if that needs no agent

    A branch which conflicts with its target only in the history needs no
    agent, since rebase_onto() keeps the entries from both sides. Nor does
    one which is just behind, but that is only rebased once its pipeline
    passes, so that it is ready to merge: rebasing it each time the target
    moves would otherwise mean a pipeline each time.

    Once the pipeline passes, or fails only where the pipeline fix finds
    that the series is not to blame, the series is known to be good, so the
    rebase is pushed without running the pipeline again. Wait for any
    pipeline to finish first, and for the pipeline fix to look at a failure,
    so that the results are not lost. A subtree update is pulled again
    instead, so is left alone.

    Pushing to the branch resets its approvals. An approved MR which is
    just behind is rebased by GitLab when it is merged, which keeps them,
    so leave it alone. A conflict in the history needs the rebase here, so
    the MR is told that it needs approving again.

    Args:
        remote (str): Remote name
        merge_req (PickmanMr): MR which is behind or has conflicts
        dbs (Database): Database instance, for how a failure was handled
        target (str): Target branch
        fixing (bool): True if the pipeline fix runs after this, so that it
            can be left to look at a failure first

    Returns:
        int: 1 if the branch is dealt with, 0 if it is already rebased or
            the pipeline has yet to be dealt with, or None to leave the
            branch as it is, or to the agent if it has a real conflict or
            cannot be rebased after all
    """
    mr_iid = merge_req.iid
    branch = merge_req.source_branch
    upstream = f'{remote}/{target}'
    conflicts = merge_req.has_conflicts
    if mr_subtree(merge_req) or (conflicts and not history_only_conflict(
            upstream, f'{remote}/{branch}')):
        return None

    # GitLab may not yet have noticed an earlier rebase
    try:
        run_git(['merge-base', '--is-ancestor', upstream, f'{remote}/{branch}'])
        return 0
    except command.CommandExc:
        pass
    pipeline_id, status, fix, good = _last_pipeline(remote, merge_req, dbs)
    if status in PIPELINE_BUSY or (status == 'failed' and fixing and not fix):
        tout.info(f'MR !{mr_iid}: waiting for pipeline {pipeline_id} to be '
                  f'dealt with before rebasing')
        return 0
    if not conflicts and not good:
        return None
    approved = bool(gitlab_api.get_mr_approvers(remote, mr_iid))
    if approved and not conflicts:
        tout.info(f'MR !{mr_iid}: approved, so leaving the rebase to the '
                  'merge')
        return 0

    tout.info('')
    why = f'conflicts only in {HISTORY_FILE}' if conflicts else 'is behind'
    tout.info(f'MR !{mr_iid}: {why}, rebasing...')
    checkout_mr_branch(remote, branch)
    if not rebase_onto(upstream)[0]:
        tout.warning(f'MR !{mr_iid}: cannot rebase without the agent')
        return None
    try:
        gitlab_api.push_branch(remote, branch, force=True,
                               skip_ci=bool(good))
    except command.CommandExc:
        _push_failed(remote, mr_iid, 'the rebased branch')
    else:
        if good:
            tout.info(f'MR !{mr_iid}: {good}, so it is not run again')
        if conflicts:
            msg = (f'Rebased onto {target}, since the only conflict is in '
                   f'{HISTORY_FILE}, where both sides add entries. Both are '
                   f'kept and no other change is made.')
            if good:
                msg += f' {good}, so it is not run again.'
            if approved:
                msg += (' The push resets the approval, so this needs '
                        'approving again.')
            gitlab_api.reply_to_mr(remote, mr_iid, msg)
    return 1


def _rebase_mr_branch(remote, merge_req, dbs, target):
    """Rebase an MR branch onto the target before attempting a pipeline fix

    When a branch needs rebasing, the pipeline failure may be caused by the
    stale base rather than by the cherry-picked commits. The branch is only
    rebased locally, so that the agent looks at the failure on the new base,
    as part of the same attempt. Pushing the rebase by itself would start a
    full pipeline which counts as no attempt, and while the target keeps
    moving, each failure would lead to another.

    Args:
        remote (str): Remote name
        merge_req (PickmanMr): MR with a failed pipeline
        dbs (Database): Database instance for tracking fix attempts
        target (str): Target branch

    Returns:
        True if the branch is rebased, False if the rebase failed (e.g.
        conflicts), or None if no rebase is needed
    """
    if not merge_req.needs_rebase and not merge_req.has_conflicts:
        return None

    mr_iid = merge_req.iid
    branch = merge_req.source_branch
    if merge_req.has_conflicts:
        tout.info(f'MR !{mr_iid}: has conflicts, rebasing before '
                  f'pipeline fix...')
    else:
        tout.info(f'MR !{mr_iid}: needs rebase, rebasing before '
                  f'pipeline fix...')
    subtree = mr_subtree(merge_req)
    problem = None
    if subtree:
        if not _recreate_subtree(remote, merge_req, target, subtree):
            problem = 'the subtree update cannot be pulled again'
    else:
        checkout_mr_branch(remote, branch)
        ok, conflicts = rebase_onto(f'{remote}/{target}')
        if not ok:
            problem = 'it cannot be rebased'
            if conflicts:
                problem += f' (conflicts in {", ".join(conflicts)})'

    # Record the failure, so that it is not tried again on every poll
    if problem:
        tout.warning(f'MR !{mr_iid}: {problem}')
        gitlab_api.reply_to_mr(
            remote, mr_iid,
            f'Pipeline {merge_req.pipeline_id} failed, but the branch needs '
            f'updating to {target} first and {problem}. Please update it by '
            'hand.')
        dbs.pfix_add(mr_iid, merge_req.pipeline_id, 0, 'rebase_failed')
        dbs.commit()
        return False
    return True


# Files which no CI job reads, so a change to them cannot affect a result
NO_JOBS_READ = {HISTORY_FILE}

# Most characters of the agent's diagnosis to post on a merge request
DIAGNOSIS_LEN = 2000

# Job statuses which do not count as failing: passed, or never started in a
# full run, e.g. because the job needs a manual one, such as the variants of a
# sage lab board
JOB_DONE = ('success', 'manual', 'skipped')

# Pipeline statuses whose job results can be carried over
PIPELINE_DONE = ('success', 'failed', 'canceled')


def jobs_affected(base_sha, head):
    """Check whether a change between two commits can affect any CI job

    For now the only change taken as safe is one to files which no job
    reads.

    Args:
        base_sha (str): Commit which the job results are for
        head (str): New commit

    Returns:
        bool: True if a job may give a different result for head, or the
            commits cannot be compared
    """
    try:
        changed = run_git(['diff', '--name-only', base_sha, head])
    except command.CommandExc:
        return True
    return bool(set(changed.splitlines()) - NO_JOBS_READ)


def _job_view(remote, merge_req, dbs):
    """Get the latest result of each job for a merge request

    The merge request's pipeline may be one which runs only some jobs. Its
    results then combine with those of the pipeline it carries over results
    from, and of any others which carry over from that one.

    Args:
        remote (str): Remote name
        merge_req (PickmanMr): Merge request, with its current pipeline
        dbs (Database): Database instance

    Returns:
        tuple: (base_id, base_sha, statuses), where base_id is the pipeline
            which runs every job, base_sha is the commit it runs on and
            statuses is a dict of job name -> latest status; or None if a
            pipeline cannot be read
    """
    run = dbs.cirun_latest(merge_req.iid)
    base_id = merge_req.pipeline_id
    if run and run.pipeline_id == base_id:
        base_id = run.base_id
    base = gitlab_api.get_pipeline_jobs(remote, base_id)
    if not base:
        return None
    statuses = dict(base.jobs)
    for later in dbs.cirun_since(merge_req.iid, base_id):
        jobs = gitlab_api.get_pipeline_jobs(remote, later.pipeline_id)
        if not jobs:
            return None
        statuses.update(jobs.jobs)
    return base_id, base.sha, statuses


def _push_new_version(remote, mr_iid, branch):
    """Push a new version of a merge request and run its pipeline

    A pipeline still running on an older version only tests code which is
    now gone, while sharing the lab's boards with the new pipeline and so
    slowing both. So cancel any such pipeline once the push is done. The
    list is taken before the push, so it cannot include the new pipeline.

    Args:
        remote (str): Remote name
        mr_iid (int): Merge request IID
        branch (str): Branch to push

    Raises:
        command.CommandExc: if the push fails, in which case nothing is
            cancelled
    """
    busy = gitlab_api.get_busy_pipelines(remote, mr_iid, PIPELINE_BUSY)
    gitlab_api.push_branch(remote, branch, force=True, skip_ci=False)
    for pipeline_id in busy:
        if gitlab_api.cancel_pipeline(remote, pipeline_id):
            tout.info(f'MR !{mr_iid}: cancelled pipeline {pipeline_id}, '
                      f'which is for an older version')


def _push_with_ci(remote, merge_req, dbs):
    """Push a branch, running a pipeline if anything the jobs read changes

    If the change since the merge request's last finished pipeline only
    touches files which no job reads, or there is no change at all, running
    the jobs again would just retry them. Push with ci.skip instead, so the
    results of that pipeline stand: a failure stays failed until something
    changes it. Otherwise every job runs.

    Args:
        remote (str): Remote name
        merge_req (PickmanMr): Merge request
        dbs (Database): Database instance

    Returns:
        str: Note for the merge request about the pipeline, or ''
    """
    branch = merge_req.source_branch
    merge_req, _ = _current_pipeline(remote, merge_req, dbs)
    view = None
    if merge_req.pipeline_status in PIPELINE_DONE:
        view = _job_view(remote, merge_req, dbs)
    if not view or jobs_affected(view[1], run_git(['rev-parse', 'HEAD'])):
        _push_new_version(remote, merge_req.iid, branch)
        return ''

    base_id, base_sha, statuses = view
    gitlab_api.push_branch(remote, branch, force=True)
    failing = sorted(name for name, status in statuses.items()
                     if status not in JOB_DONE)
    note = (f'\n\nNo pipeline is needed: nothing which the jobs read has '
            f'changed since pipeline {base_id} (commit {base_sha[:12]}), so '
            f'its results stand.')
    if failing:
        note += f' Still failing: {", ".join(failing)}.'
    tout.info(f'MR !{merge_req.iid}: no pipeline needed')
    return note


def _current_pipeline(remote, merge_req, dbs):
    """Find the pipeline which last ran for a merge request

    A push with ci.skip runs nothing, but leaves a skipped head pipeline,
    which says nothing about the merge request, so use the newest one which
    is not skipped instead. That includes pickman's own pipelines which run
    only some jobs: these do not become the head pipeline, so also put one
    in place of the head pipeline when it is for the merge request's commit
    and is newer.

    Args:
        remote (str): Remote name
        merge_req (PickmanMr): Merge request
        dbs (Database): Database instance

    Returns:
        tuple: (PickmanMr, CiRun), with the CiRun None if the pipeline is not
            one of pickman's
    """
    if merge_req.pipeline_status == 'skipped':
        last = gitlab_api.get_last_pipeline(remote, merge_req.iid)
        if not last:
            return merge_req, None
        merge_req = merge_req._replace(pipeline_id=last[0],
                                       pipeline_status=last[1])
        run = dbs.cirun_latest(merge_req.iid)
        return merge_req, (run if run and run.pipeline_id == last[0]
                           else None)
    if not merge_req.sha:
        return merge_req, None
    run = dbs.cirun_latest(merge_req.iid)
    if (not run or run.sha != merge_req.sha or
            (merge_req.pipeline_id or 0) > run.pipeline_id):
        return merge_req, None
    jobs = gitlab_api.get_pipeline_jobs(remote, run.pipeline_id)
    return merge_req._replace(pipeline_id=run.pipeline_id,
                              pipeline_status=jobs.status if jobs else None,
                              ), run


def _report_run_passed(remote, merge_req, run, dbs):
    """Report on a merge request that pickman's own pipeline passed

    pickman does not merge, so say which jobs passed where, for whoever does.

    Args:
        remote (str): Remote name
        merge_req (PickmanMr): Merge request, with the pipeline in place
        run (CiRun): The pipeline which passed
        dbs (Database): Database instance
    """
    view = _job_view(remote, merge_req, dbs)
    failing = sorted(name for name, status in view[2].items()
                     if status not in JOB_DONE) if view else []
    msg = (f'Pipeline {run.pipeline_id} passed, running only: '
           f'{", ".join(run.jobs)}. The other jobs passed in pipeline '
           f'{run.base_id}.')
    if failing:
        msg += (f'\n\nStill failing, as in other merge requests: '
                f'{", ".join(failing)}')
    gitlab_api.reply_to_mr(remote, merge_req.iid, msg)
    dbs.cirun_set_reported(run.pipeline_id)
    dbs.commit()
    tout.info(f'MR !{merge_req.iid}: pipeline {run.pipeline_id} passed')


# What test/py prints when it gives up on a board, see handle_exception() in
# test/py/console_base.py
LAB_MARKERS = ('Lab failure: ', 'Lab timeout: ')

# CI stages whose jobs use lab boards, see .gitlab-ci.yml. test/py prints the
# same markers when a QEMU U-Boot does not reach its prompt, so in any other
# stage they show that the code under test is at fault
LAB_STAGES = ('sage-lab', 'sjg-lab', 'sjg-lab-slow')

# What labgrid prints when someone else holds the board's place, in which case
# test/py never gets as far as the console
PLACE_MARKERS = ('is not acquired by your user', 'is not acquired on this '
                 'computer', 'is acquired by a different user')

# Start of labgrid's error line
LABGRID_PREFIX = 'labgrid-client: '

# What a lab job prints when the code under test is at fault: labgrid's build
# of U-Boot fails, make stops, the build leaves no U-Boot to write to the
# board, or U-Boot stops before its prompt. test/py still gives up on the
# board, since it only sees the console vanish
CODE_MARKERS = ('build failed:', ': *** [', 'Local file ',
                'Please RESET the board')

# What a lab job prints when the lab's disk is full, which can break the
# build too
DISK_FULL = 'No space left on device'

# Start of each line of a job log: GitLab's timestamp and stream
RE_LOG_PREFIX = re.compile(r'^\d{4}-\d\d-\d\dT[\d:.]+Z \S+ ?')

# Terminal colour codes in a job log
RE_COLOUR = re.compile(r'\x1b\[[\d;]*[mK]')


def lab_failure(log_tail):
    """Find why a job could not use its lab board, from the job's log

    This covers test/py giving up on the board, and labgrid refusing the
    board because someone else holds its place. A job whose build of U-Boot
    fails, or whose U-Boot stops before its prompt, is not a lab failure,
    even if test/py gives up on the board, unless the lab's disk is full

    Args:
        log_tail (str): The end of the job's log

    Returns:
        tuple: (reason, error), where reason is test/py's 'Lab failure: ...'
            line or labgrid's error line, and error is the line before it,
            which normally gives the error behind it, or '' if there is
            none; or None if the job does not fail in either way, or the
            code under test is at fault
    """
    lines = [RE_COLOUR.sub('', RE_LOG_PREFIX.sub('', line)).strip()
             for line in (log_tail or '').splitlines()]
    if (not any(DISK_FULL in line for line in lines) and
            any(marker in line for line in lines for marker in CODE_MARKERS)):
        return None
    for i, line in enumerate(lines):
        pos = min((line.find(marker) for marker in LAB_MARKERS
                   if marker in line), default=-1)
        if pos == -1 and any(marker in line for marker in PLACE_MARKERS):
            pos = max(line.find(LABGRID_PREFIX), 0)
        if pos != -1:
            error = next((prev for prev in reversed(lines[:i]) if prev), '')
            return line[pos:], error
    return None


def _lab_note(lab):
    """Describe the jobs which fail because of the lab

    Args:
        lab (dict): Job name -> (FailedJob, (reason, error))

    Returns:
        str: Note for the merge request, or '' if there are no such jobs
    """
    if not lab:
        return ''
    lines = []
    for name, (job, (reason, error)) in sorted(lab.items()):
        lines.append(f'- [{name}]({job.web_url}): {reason}')
        if error:
            lines.append(f'  - {error}')
    return ('\n\nNot attempted, since test/py gave up on the lab board or '
            'could not get it; please check the board, or the log if U-Boot '
            'may not reach its prompt:\n' + '\n'.join(lines))


def _select_failed_jobs(remote, merge_req, dbs, attempt):
    """Work out which of a pipeline's failed jobs to try to fix

    Lab jobs where test/py gives up on the board are left out, as are jobs
    which also fail in other merge requests, since this series is not what
    breaks them. If nothing is left, say so on the merge request and record
    the pipeline, so that it is not looked at again.

    Args:
        remote (str): Remote name
        merge_req (PickmanMr): MR with a failed pipeline
        dbs (Database): Database instance for tracking fix attempts
        attempt (int): Current fix attempt number

    Returns:
        tuple: (failed_jobs, note), where failed_jobs lists the FailedJob
            tuples to fix and note is a note for the merge request about the
            jobs left out; or None if there is nothing to fix
    """
    mr_iid = merge_req.iid
    failed_jobs = gitlab_api.get_failed_jobs(remote, merge_req.pipeline_id)
    if not failed_jobs:
        tout.info(f'MR !{mr_iid}: no failed jobs found')
        dbs.pfix_add(mr_iid, merge_req.pipeline_id, attempt, 'no_jobs')
        dbs.commit()
        return None

    # Leave out jobs which the lab breaks
    lab = {}
    for job in failed_jobs:
        found = job.stage in LAB_STAGES and lab_failure(job.log_tail)
        if found:
            lab[job.name] = job, found
    failed_jobs = [job for job in failed_jobs if job.name not in lab]
    note = _lab_note(lab)

    # Leave out jobs which fail in other merge requests too
    shared = gitlab_api.get_shared_failures(
        remote, mr_iid, [job.name for job in failed_jobs])
    if shared:
        note += ('\n\nNot attempted, since these also fail in other '
                 'merge requests:\n' + '\n'.join(
                     f'- {name} (' +
                     ', '.join(f'!{iid}' for iid in iids) + ')'
                     for name, iids in sorted(shared.items())))
        failed_jobs = [job for job in failed_jobs if job.name not in shared]

    if not failed_jobs:
        tout.info(f'MR !{mr_iid}: no failed job is down to this series, not '
                  f'attempting a fix')
        gitlab_api.reply_to_mr(
            remote, mr_iid,
            f'Pipeline {merge_req.pipeline_id}: no failed job looks to be '
            f'caused by this series, so this looks like a lab or '
            f'infrastructure problem.{note}')
        dbs.pfix_add(mr_iid, merge_req.pipeline_id, 0,
                     'lab' if lab else 'shared')
        dbs.commit()
        return None
    return failed_jobs, note


def _fix_changes_branch(before):
    """Check whether the agent changes the branch

    A rebase before the fix changes what is tested, but only by bringing in
    the target's changes, which do not touch the failures this series may
    cause. So it is the agent's change which counts.

    Args:
        before (str): Commit which the agent starts from

    Returns:
        bool: True if HEAD differs from that commit, apart from the history
            file
    """
    return bool(run_git(['diff', '--name-only', before, 'HEAD', '--', '.',
                         f':!{HISTORY_FILE}']))


def _report_no_change(remote, merge_req, dbs, attempt, conversation_log,
                      note, rebased):
    """Report a fix attempt in which the agent changes nothing

    Running the failed jobs again on the same code would just retry them, so
    report the agent's diagnosis instead, for someone to act on. Any rebase
    before the fix is dropped too, since pushing it by itself would run the
    pipeline again.

    Args:
        remote (str): Remote name
        merge_req (PickmanMr): MR with a failed pipeline
        dbs (Database): Database instance for tracking fix attempts
        attempt (int): Current fix attempt number
        conversation_log (str): The agent's output
        note (str): Note about the jobs left out, from _select_failed_jobs()
        rebased (bool): True if the branch is rebased before the fix
    """
    mr_iid = merge_req.iid
    dbs.pfix_add(mr_iid, merge_req.pipeline_id, attempt, 'no_change')
    dbs.commit()

    # The diagnosis comes at the end, so keep whole paragraphs from there
    diagnosis = conversation_log
    if len(diagnosis) > DIAGNOSIS_LEN:
        diagnosis = diagnosis[-DIAGNOSIS_LEN:]
        para = diagnosis.find('\n\n')
        if para >= 0:
            diagnosis = diagnosis[para + 2:]
        diagnosis = f'(The start of the output is left out)\n\n{diagnosis}'
    why = ''
    if rebased:
        why = (' Nor is the branch rebased, since pushing the rebase by '
               'itself would run them again too.')
    gitlab_api.reply_to_mr(
        remote, mr_iid,
        f'Pipeline fix (attempt {attempt}): the agent made no change, so the '
        f'failed jobs are not run again.{why} Its diagnosis:\n\n'
        f'{diagnosis}{note}')
    tout.info(f'MR !{mr_iid}: pipeline fix made no change '
              f'(attempt {attempt})')


def _attempt_pipeline_fix(remote, merge_req, dbs, target, attempt, *,
                          selected, rebased):
    """Run the agent to fix a failed pipeline and report the result

    Invokes the fix agent, then pushes the result and updates the MR
    description and history on success, or posts a failure comment
    otherwise.

    Args:
        remote (str): Remote name
        merge_req (PickmanMr): MR with a failed pipeline
        dbs (Database): Database instance for tracking fix attempts
        target (str): Target branch
        attempt (int): Current fix attempt number
        selected (tuple): (failed_jobs, note) from
            _select_failed_jobs()
        rebased (bool): True if the branch is already checked out and
            rebased onto the target, by _rebase_mr_branch()
    """
    mr_iid = merge_req.iid
    failed_jobs, note = selected

    # Run agent to fix the failures
    if not rebased:
        checkout_mr_branch(remote, merge_req.source_branch)
    before = run_git(['rev-parse', 'HEAD'])
    success, conversation_log = agent.fix_pipeline(
        mr_iid,
        merge_req.source_branch,
        failed_jobs,
        remote,
        target,
        mr_description=merge_req.description,
        attempt=attempt,
        rebased=rebased,
    )

    if success and not _fix_changes_branch(before):
        _report_no_change(remote, merge_req, dbs, attempt, conversation_log,
                          note, rebased)
        return

    status = 'success' if success else 'failure'
    dbs.pfix_add(mr_iid, merge_req.pipeline_id, attempt, status)
    dbs.commit()

    if success:
        # Record the fix first, so that the push takes the record with it
        update_history_pipeline_fix(merge_req.source_branch, failed_jobs,
                                    conversation_log, attempt)

        # Push the fix branch to the original MR branch
        try:
            ci_note = _push_with_ci(remote, merge_req, dbs)
        except command.CommandExc:
            _push_failed(remote, mr_iid, f'the fix from attempt {attempt}')
            _abort_in_progress()
            return

        # Update MR description with fix log
        old_desc = merge_req.description
        job_names = ', '.join(j.name for j in failed_jobs)
        new_desc = (f"{old_desc}\n\n### Pipeline fix (attempt {attempt})"
                    f"\n\n**Failed jobs:** {job_names}\n\n"
                    f"**Response:**\n{conversation_log}")
        gitlab_api.update_mr_desc(remote, mr_iid, new_desc)

        # Post a comment summarising the fix
        gitlab_api.reply_to_mr(
            remote, mr_iid,
            f'Pipeline fix (attempt {attempt}): '
            f'fixed failed job(s) {job_names}.\n\n'
            f'{conversation_log[:2000]}{note}{ci_note}')

        tout.info(f'MR !{mr_iid}: pipeline fix pushed (attempt {attempt})')
    else:
        gitlab_api.reply_to_mr(
            remote, mr_iid,
            f'Pipeline fix attempt {attempt} failed. '
            f'Agent output:\n\n{conversation_log[:1000]}{note}')
        tout.error(f'MR !{mr_iid}: pipeline fix failed '
                   f'(attempt {attempt})')
        _abort_in_progress()


def process_pipeline_failures(remote, mrs, dbs, target, max_retries):
    """Process pipeline failures on open MRs

    Checks each MR for failed pipelines and uses Claude agent to diagnose
    and fix them. Tracks attempts in the database to avoid reprocessing.

    Args:
        remote (str): Remote name
        mrs (list): List of active (non-skipped) PickmanMr tuples
        dbs (Database): Database instance for tracking fix attempts
        target (str): Target branch
        max_retries (int): Maximum fix attempts per MR

    Returns:
        int: Number of MRs with pipeline fixes attempted
    """
    # Save current branch to restore later
    original_branch = run_git(['rev-parse', '--abbrev-ref', 'HEAD'])

    # Fetch to get latest remote state
    tout.info(f'Fetching {remote}...')
    run_git(['fetch', remote])

    processed = 0
    for merge_req in mrs:
        mr_iid = merge_req.iid
        merge_req, run = _current_pipeline(remote, merge_req, dbs)
        if run and merge_req.pipeline_status == 'success' and not run.reported:
            _report_run_passed(remote, merge_req, run, dbs)

        # Skip if pipeline is not failed or has no pipeline
        if merge_req.pipeline_status != 'failed':
            continue
        if merge_req.pipeline_id is None:
            continue

        # Skip if this pipeline was already handled
        if dbs.pfix_has(mr_iid, merge_req.pipeline_id):
            continue

        # Rebasing and fixing are only for failures this series may cause
        attempt = dbs.pfix_count(mr_iid) + 1
        selected = _select_failed_jobs(remote, merge_req, dbs, attempt)
        if not selected:
            continue

        # Check retry limit
        if attempt > max_retries:
            tout.info(f'MR !{mr_iid}: reached fix retry limit '
                      f'({max_retries}), skipping')
            gitlab_api.reply_to_mr(
                remote, mr_iid,
                f'Pipeline fix: reached retry limit ({max_retries} '
                f'attempts). Manual intervention required.')
            dbs.pfix_add(mr_iid, merge_req.pipeline_id, attempt, 'skipped')
            dbs.commit()
            continue

        # The rebase is part of this attempt, not a separate pipeline
        rebased = _rebase_mr_branch(remote, merge_req, dbs, target)
        if rebased is False:
            continue

        tout.info('')
        tout.info(f'MR !{mr_iid}: pipeline {merge_req.pipeline_id} failed, '
                  f'attempting fix (attempt {attempt}/{max_retries})...')

        _attempt_pipeline_fix(remote, merge_req, dbs, target, attempt,
                              selected=selected, rebased=bool(rebased))
        processed += 1

    # Restore original branch
    if processed:
        _return_to(original_branch)

    return processed


def update_history_pipeline_fix(branch_name, failed_jobs, conversation_log,
                                attempt):
    """Append pipeline fix handling to .pickman-history

    Args:
        branch_name (str): Branch name for the MR
        failed_jobs (list): List of FailedJob tuples that were fixed
        conversation_log (str): Agent conversation log
        attempt (int): Fix attempt number
    """
    job_summary = '\n'.join(
        f'- {j.name} ({j.stage})'
        for j in failed_jobs
    )

    entry = f'''### Pipeline fix: {date.today()} (attempt {attempt})

Branch: {branch_name}

Failed jobs:
{job_summary}

### Conversation log
{conversation_log}

---

'''

    # Append to history file
    existing = ''
    if os.path.exists(HISTORY_FILE):
        with open(HISTORY_FILE, 'r', encoding='utf-8') as fhandle:
            existing = fhandle.read()

    with open(HISTORY_FILE, 'w', encoding='utf-8') as fhandle:
        fhandle.write(existing + entry)

    # Commit the history file
    run_git(['add', '-f', HISTORY_FILE])
    run_git(['commit', '-m',
             f'pickman: Record pipeline fix for {branch_name}'])


def update_history(branch_name, comments, conversation_log):
    """Append review handling to .pickman-history

    Args:
        branch_name (str): Branch name for the MR
        comments (list): List of comments that were addressed
        conversation_log (str): Agent conversation log
    """
    comment_summary = '\n'.join(
        f'- [{c.author}]: {c.body[:100]}...'
        for c in comments
    )

    entry = f'''### Review: {date.today()}

Branch: {branch_name}

Comments addressed:
{comment_summary}

### Conversation log
{conversation_log}

---

'''

    # Append to history file
    existing = ''
    if os.path.exists(HISTORY_FILE):
        existing = tools.read_file(HISTORY_FILE, binary=False)

    tools.write_file(HISTORY_FILE, existing + entry, binary=False)

    # Commit the history file
    run_git(['add', '-f', HISTORY_FILE])
    run_git(['commit', '-m',
             f'pickman: Record review handling for {branch_name}'])


def do_review(args, dbs):
    """Check open pickman MRs and handle comments

    Lists open MRs created by pickman, checks for human comments, and uses
    Claude agent to address them.

    Args:
        args (Namespace): Parsed arguments with 'remote' attribute
        dbs (Database): Database instance

    Returns:
        int: 0 on success, 1 on failure
    """
    remote = args.remote

    # Get open pickman MRs
    mrs = gitlab_api.get_open_pickman_mrs(remote)
    if mrs is None:
        return 1

    if not mrs:
        tout.info('No open pickman MRs found')
        return 0

    tout.info(f'Found {len(mrs)} open pickman MR(s):')
    for merge_req in mrs:
        tout.info(f"  !{merge_req.iid}: {merge_req.title}")

    process_mr_reviews(remote, mrs, dbs)

    return 0


def parse_mr_description(desc):
    """Parse a pickman MR description to extract source and last commit

    Args:
        desc (str): MR description text

    Returns:
        tuple: (source_branch, last_commit_hash) or (None, None)
            if not parseable
    """
    # Extract source branch from "## date: source_branch" line
    source_match = re.search(r'^## [^:]+: (.+)$', desc, re.MULTILINE)
    if not source_match:
        return None, None
    source = source_match.group(1)

    # Extract commits from '- hash subject' lines (must be at least 7 chars)
    commit_matches = re.findall(r'^- ([a-f0-9]{7,}) ', desc, re.MULTILINE)
    if not commit_matches:
        return None, None

    # Last commit is the last one in the list
    last_hash = commit_matches[-1]

    return source, last_hash


def process_merged_mrs(remote, source, dbs):
    """Check for merged MRs and update the database

    Each merged MR which pickman has a record of is marked as merged, whatever
    its source. The source position moves on for the MRs from this source.

    Args:
        remote (str): Remote name
        source (str): Source branch name to filter by
        dbs (Database): Database instance

    Returns:
        int: Number of MRs processed, or -1 on error
    """
    merged_mrs = gitlab_api.get_merged_pickman_mrs(remote)
    if merged_mrs is None:
        return -1

    marked = 0
    for merge_req in merged_mrs:
        rec = dbs.mergereq_get(merge_req.iid)
        if rec and rec[4] != 'merged':
            dbs.mergereq_set_status(merge_req.iid, 'merged')
            marked += 1
    if marked:
        dbs.commit()
        tout.info(f'Marked {marked} merge request(s) as merged')

    processed = 0
    for merge_req in merged_mrs:
        mr_source, last_hash = parse_mr_description(merge_req.description)

        # Only process MRs for the requested source branch
        if mr_source != source:
            continue

        # Check if this MR's last commit is newer than current database
        current = dbs.source_get(source)
        if not current:
            continue

        # Resolve the short hash to full hash
        try:
            full_hash = run_git(['rev-parse', last_hash])
        except Exception:  # pylint: disable=broad-except
            tout.warning(f"Could not resolve commit '{last_hash}' from "
                         f"MR !{merge_req.iid}")
            continue

        # Skip if already at this position
        if full_hash == current:
            continue

        # Check if this commit is newer than current (current is ancestor of it)
        try:
            # Is current an ancestor of last_hash? (meaning last_hash is newer)
            run_git(['merge-base', '--is-ancestor', current, full_hash])
        except Exception:  # pylint: disable=broad-except
            continue  # current is not an ancestor, so last_hash is not newer

        # Update database
        short_old = current[:12]
        short_new = full_hash[:12]
        tout.info(f"MR !{merge_req.iid} merged, updating '{source}': "
                  f'{short_old} -> {short_new}')
        dbs.source_set(source, full_hash)
        dbs.commit()
        processed += 1

    return processed


def do_step(args, dbs):
    """Create an MR if below the max allowed

    Checks for merged pickman MRs and updates the database, then checks for
    open pickman MRs. If open MRs exist, processes any review comments. If
    the number of open MRs is below max_mrs, runs apply with push to create
    a new one.

    Args:
        args (Namespace): Parsed arguments with 'source', 'remote', 'target',
            'max_mrs'
        dbs (Database): Database instance

    Returns:
        int: 0 on success, 1 on failure
    """
    try:
        ret = _do_step(args, dbs)
    except (requests.exceptions.ConnectionError,
            requests.exceptions.Timeout) as exc:
        tout.error(f'step failed with connection error: {exc}')
        return 1

    # Surface the parked-conflict backlog at the end of every run, so it does
    # not sit silently in the database.  This is a nicety, so it must never
    # break the step itself
    source_id = dbs.source_get_id(args.source) if dbs else None
    if source_id:
        warn = parked_warning(args.source, status_parked(dbs, source_id))
        if warn:
            tout.warning(warn)
        unpushed = status_parked(dbs, source_id, (UNPUSHED,))
        if unpushed:
            tout.error(f'{len(unpushed)} commit(s) for {args.source} are '
                       'picked but not in a merge request, since a push '
                       f"failed - run 'pickman parked {args.source} --retry "
                       "--push' to try them again")
    return ret


def fetch_source(source):
    """Fetch the remote which a source branch comes from

    New commits are found by comparing the source's position in the database
    with the local remote-tracking branch, so nothing new is seen unless that
    branch is up to date.

    Args:
        source (str): Source branch, e.g. 'us/main'

    Returns:
        bool: True if the remote was fetched, False if the source does not
            name a remote or the fetch failed
    """
    remote = source.split('/', 1)[0] if '/' in source else None
    if not remote or remote not in run_git(['remote']).split():
        return False
    tout.info(f'Fetching {remote}...')
    try:
        run_git(['fetch', remote])
    except command.CommandExc as exc:
        tout.warning(f'Failed to fetch {remote}: {exc}')
        return False
    return True


def _do_step(args, dbs):
    """Internal implementation of do_step"""
    remote = args.remote
    source = args.source

    # First check for merged MRs and update database
    processed = process_merged_mrs(remote, source, dbs)
    if processed < 0:
        return 1

    # Check for open pickman MRs
    mrs = gitlab_api.get_open_pickman_mrs(remote)
    if mrs is None:
        return 1

    # Separate skipped and active MRs
    active_mrs = [m for m in mrs if SKIPPED_TAG not in m.title]
    skipped_mrs = [m for m in mrs if SKIPPED_TAG in m.title]

    if mrs:
        if active_mrs:
            tout.info(f'Found {len(active_mrs)} open pickman MR(s):')
            for merge_req in active_mrs:
                tout.info(f"  !{merge_req.iid}: {merge_req.title}")
        if skipped_mrs:
            tout.info(f'Found {len(skipped_mrs)} skipped pickman MR(s):')
            for merge_req in skipped_mrs:
                tout.info(f"  !{merge_req.iid}: {merge_req.title}")

        # Process any review comments on all open MRs (including skipped,
        # in case they have an unskip request)
        process_mr_reviews(remote, mrs, dbs, args.target,
                           fixing=args.fix_retries > 0)

        # Process pipeline failures on active MRs only
        if active_mrs and args.fix_retries > 0:
            process_pipeline_failures(remote, active_mrs, dbs,
                                      args.target, args.fix_retries)

    # Process subtree updates and advance past fully-processed merges
    # regardless of MR count, since these don't create MRs
    fetch_source(source)
    info, ret = _prepare_get_commits(dbs, source, remote, args.target,
                                     getattr(args, 'tip', None))
    if ret is not None:
        if ret:
            return ret
        return 0

    # Only block new MR creation if we've reached the max allowed open MRs
    max_mrs = args.max_mrs
    if len(active_mrs) >= max_mrs:
        tout.info('')
        tout.info(f'Already have {len(active_mrs)} open MR(s) (max: {max_mrs})')
        return 0

    # No pending MRs, run apply with push
    # First fetch to get latest remote state
    tout.info(f'Fetching {remote}...')
    run_git(['fetch', remote])

    if active_mrs:
        tout.info('Creating another MR...')
    else:
        tout.info('No pending pickman MRs, creating new one...')
    args.push = True
    args.branch = None  # Let do_apply generate branch name
    return do_apply(args, dbs, info=info)


def _request_poll(request):
    """Ask a running poll to act on a request once its round is done

    Args:
        request (str): Request to make, one of POLL_REQUESTS

    Returns:
        int: 0 on success
    """
    tools.write_file(REQUEST_FNAME, request, binary=False)
    tout.info(f"Asked 'poll' to {request} once its round is done")
    return 0


def do_stop(args, dbs):  # pylint: disable=unused-argument
    """Ask a running poll to stop once its round is done

    Args:
        args (Namespace): Parsed arguments
        dbs (Database): Database instance

    Returns:
        int: 0 on success
    """
    return _request_poll('stop')


def do_restart(args, dbs):  # pylint: disable=unused-argument
    """Ask a running poll to restart once its round is done

    The poll runs again with the same arguments, so it picks up any change
    to pickman's code.

    Args:
        args (Namespace): Parsed arguments
        dbs (Database): Database instance

    Returns:
        int: 0 on success
    """
    return _request_poll('restart')


def _take_request(signalled):
    """Get any request for the poll to stop or restart, removing it

    Args:
        signalled (list of str): Requests made by signals

    Returns:
        str: Request ('stop' or 'restart'), or None if there is none
    """
    if signalled:
        return signalled[0]
    if not os.path.exists(REQUEST_FNAME):
        return None
    request = tools.read_file(REQUEST_FNAME, binary=False).strip()
    os.remove(REQUEST_FNAME)
    if request not in POLL_REQUESTS:
        tout.warning(f"Ignoring unknown request '{request}' in "
                     f'{REQUEST_FNAME}')
        return None
    return request


def _poll_sleep(interval, signalled):
    """Sleep between rounds, waking early if there is a request

    Args:
        interval (int): Seconds to sleep
        signalled (list of str): Requests made by signals

    Returns:
        str: Request ('stop' or 'restart'), or None if there is none
    """
    end = time.monotonic() + interval
    while True:
        request = _take_request(signalled)
        left = end - time.monotonic()
        if request or left <= 0:
            return request
        time.sleep(min(left, REQUEST_CHECK))


def _restart_poll(dbs):
    """Run pickman again with the same arguments, to pick up new code

    Args:
        dbs (Database): Database instance, closed before restarting
    """
    tout.info('Restarting at request')
    if dbs:
        dbs.close()
    sys.stdout.flush()
    sys.stderr.flush()
    os.execv(sys.executable, [sys.executable] + sys.argv)


def _left_in_progress():
    """Find a git operation which is left part way through

    Returns:
        str: The operation, e.g. 'a rebase', or None if the tree is on a
            branch with nothing in progress
    """
    if _rebase_in_progress():
        return 'a rebase'
    for ref, git_args in IN_PROGRESS_OPS.items():
        res = command.run_one('git', 'rev-parse', '--verify', '--quiet', ref,
                              capture=True, raise_on_error=False)
        if not res.return_code:
            return f'a {git_args[0]}'
    res = command.run_one('git', 'symbolic-ref', '--quiet', 'HEAD',
                          capture=True, raise_on_error=False)
    if res.return_code:
        return 'a detached HEAD'
    return None


def _poll_step(args, dbs):
    """Run one round of the poll, surviving a command which fails

    A command can fail for reasons outside pickman, such as the server
    refusing an SSH connection for a fetch. Ending the poll then leaves it
    down until someone notices, so report the failure and let the next round
    try again. Any other exception is a bug, so it still stops the poll with
    its traceback.

    The next round can only start afresh if the tree is still on a branch
    with nothing in progress, which is what a refused fetch or push leaves.
    A failure part way through a rebase, say, still stops the poll, so that
    someone can look at the tree.

    Args:
        args (Namespace): Parsed arguments, as for do_step()
        dbs (Database): Database instance

    Returns:
        int: 0 on success, 1 on failure
    """
    try:
        return do_step(args, dbs)
    except command.CommandExc as exc:
        tout.error(f'Round failed: {exc}')
        stderr = getattr(exc.result, 'stderr', None)
        if stderr:
            tout.error(stderr.strip())
        state = _left_in_progress()
        if state:
            tout.error(f'stopping: {state} left in progress')
            raise
        return 1


def rc2_tag(main):
    """Find the -rc2 tag of the release which a branch is heading for

    Args:
        main (str): Branch which upstream makes its releases from

    Returns:
        str: Name of the tag, or None if the release has no -rc2 yet
    """
    try:
        tag = run_git(['describe', '--tags', '--abbrev=0', '--match',
                       'v[0-9]*', main])
    except command.CommandExc:
        return None
    match = RE_RELEASE_TAG.match(tag)

    # Just after a release, the next one has no release candidates
    if not match or not match.group(2):
        return None
    rc2 = f'{match.group(1)}-rc2'
    return rc2 if gitutil.ref_exists(rc2) else None


def _poll_switch(dbs, old, new, reason):
    """Switch the poll to another branch, from the position on the old one

    Args:
        dbs (Database): Database instance
        old (str): Branch which the poll is leaving
        new (str): Branch to switch to
        reason (str): Why the poll is switching
    """
    pos = dbs.source_get(old)
    dbs.source_set(new, pos)
    dbs.setting_set(POLL_SOURCE, new)
    dbs.commit()
    tout.info(f"Switching from '{old}' to '{new}' at {pos[:12]}: {reason}")


def poll_source(dbs, main, nxt):
    """Choose which branch the poll picks from, switching if needed

    Upstream opens its next branch at -rc2 and takes only fixes on its main
    branch from then until the release, when it merges next into main. So
    pick from main until -rc2, then from next until the release.

    On main, pick nothing past -rc2. Switch to next once it has -rc2: any
    commits up to -rc2 not yet picked then come from next, while those
    already picked from main, even past -rc2, are skipped when they reach
    next. On next, switch back to main once main has all of next, i.e.
    after the release.

    Args:
        dbs (Database): Database instance
        main (str): Branch which upstream makes its releases from
        nxt (str): Branch for the next release

    Returns:
        tuple:
            str: Branch to pick from
            str: Ref to stop at, or None for the tip of the branch
    """
    current = dbs.setting_get(POLL_SOURCE)
    if current not in (main, nxt):
        current = main
        dbs.setting_set(POLL_SOURCE, current)
        dbs.commit()
    pos = dbs.source_get(current)
    rc2 = rc2_tag(main)
    in_next = bool(rc2) and gitutil.is_ancestor(rc2, nxt)
    if current == main:
        if in_next and pos:
            _poll_switch(dbs, main, nxt, f'{rc2} is in {nxt}')
            current = nxt
    elif not in_next and gitutil.is_ancestor(nxt, main):
        _poll_switch(dbs, nxt, main, f'{main} has all of {nxt}')
        current = main
    return current, rc2 if current == main else None


def _poll_choose(args, dbs, main):
    """Set the branch for this round of the poll, if it follows next

    Args:
        args (Namespace): Parsed arguments, as for do_poll()
        dbs (Database): Database instance
        main (str): Branch which upstream makes its releases from
    """
    if not args.next:
        return
    fetch_source(main)
    if args.next.split('/')[0] != main.split('/')[0]:
        fetch_source(args.next)
    args.source, args.tip = poll_source(dbs, main, args.next)
    if args.tip:
        tout.info(f"Picking from '{args.source}' up to {args.tip}")


def do_poll(args, dbs):
    """Run step repeatedly until stopped

    Runs the step command in a loop with a configurable interval. Useful for
    automated workflows that continuously process cherry-picks.

    Between rounds, the poll stops or restarts if 'stop' or 'restart' asks it
    to. A SIGTERM asks it to stop in the same way, so the round in progress
    is not cut short.

    A round in which a command fails, such as a fetch, is reported and the
    next round tries again, so a network problem does not end the poll. If
    the failure leaves a git operation in progress, the poll still stops.

    With --next, each round chooses between the source and the next branch,
    as poll_source() describes, and the database remembers the choice.

    Args:
        args (Namespace): Parsed arguments with 'source', 'interval', 'remote',
            'target'
        dbs (Database): Database instance

    Returns:
        int: 0 on success (never returns unless interrupted)
    """
    interval = args.interval
    main = args.source
    signalled = []

    def on_term(_signum, _frame):
        tout.info('Got SIGTERM: stopping once this round is done')
        signalled.append('stop')

    tout.info(f'Polling every {interval} seconds (Ctrl+C to stop)...')
    tout.info('')

    # A request left from before this poll started is stale
    if os.path.exists(REQUEST_FNAME):
        os.remove(REQUEST_FNAME)
    old_handler = signal.signal(signal.SIGTERM, on_term)
    try:
        while True:
            _poll_choose(args, dbs, main)
            ret = _poll_step(args, dbs)
            if ret != 0:
                tout.warning(f'step returned {ret}')
            # A failure in the setup rather than in the work will happen
            # again on every pass, so looping just hides it behind a wall of
            # identical errors
            if claude.fatal_seen:
                tout.error('Stopping: the agent cannot run at all')
                tout.error(f'  {claude.fatal_seen}')
                return 1
            request = _take_request(signalled)
            if not request:
                tout.info('')
                tout.info(f'Sleeping {interval} seconds...')
                request = _poll_sleep(interval, signalled)
                tout.info('')
            if request == 'stop':
                tout.info('Stopping at request')
                return 0
            if request == 'restart':
                _restart_poll(dbs)
    except KeyboardInterrupt:
        tout.info('')
        tout.info('Polling stopped by user')
        return 0
    finally:
        signal.signal(signal.SIGTERM, old_handler)


def do_test(args, dbs):  # pylint: disable=unused-argument
    """Run tests for this module.

    Args:
        args (Namespace): Parsed arguments
        dbs (Database): Database instance

    Returns:
        int: 0 if tests passed, 1 otherwise
    """
    loader = unittest.TestLoader()
    suite = loader.loadTestsFromModule(ftest)
    runner = unittest.TextTestRunner()
    result = runner.run(suite)

    return 0 if result.wasSuccessful() else 1


# Command dispatch table
COMMANDS = {
    'add-source': do_add_source,
    'apply': do_apply,
    'check': do_check,
    'check-external': do_check_external,
    'check-gitlab': do_check_gitlab,
    'split-check': do_split_check,
    'commit-source': do_commit_source,
    'compare': do_compare,
    'count-merges': do_count_merges,
    'drift': do_drift,
    'drift-accept': do_drift_accept,
    'drift-fix': do_drift_fix,
    'list-sources': do_list_sources,
    'missed': do_missed,
    'next-merges': do_next_merges,
    'next-set': do_next_set,
    'parked': do_parked,
    'pick': do_pick,
    'poll': do_poll,
    'push-branch': do_push_branch,
    'restart': do_restart,
    'review': do_review,
    'rewind': do_rewind,
    'status': do_status,
    'step': do_step,
    'stop': do_stop,
    'switch-source': do_switch_source,
    'test': do_test,
}


# Commands which do not use the database, so need not create it
NO_DB_COMMANDS = {
    'check', 'check-external', 'check-gitlab', 'compare', 'drift-accept',
    'pick', 'push-branch', 'restart', 'split-check', 'stop', 'test',
}


def do_pickman(args):
    """Main entry point for pickman commands.

    Args:
        args (Namespace): Parsed arguments

    Returns:
        int: 0 on success, 1 on failure
    """
    tout.init(tout.INFO)

    handler = COMMANDS.get(args.cmd)
    if handler and args.cmd in NO_DB_COMMANDS:
        return handler(args, None)
    if handler:
        dbs = database.Database(DB_FNAME)
        dbs.start()
        try:
            return handler(args, dbs)
        finally:
            dbs.close()
    return 1
