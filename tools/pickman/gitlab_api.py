# SPDX-License-Identifier: GPL-2.0+
#
# Copyright 2025 Canonical Ltd.
# Written by Simon Glass <simon.glass@canonical.com>
#
"""GitLab integration for pickman - push branches and create merge requests."""

from collections import namedtuple
import configparser
from datetime import datetime, timedelta, timezone
import os
import re
import sys
import time

# Allow 'from pickman import xxx' to work via symlink
our_path = os.path.dirname(os.path.realpath(__file__))
sys.path.insert(0, os.path.join(our_path, '..'))

# pylint: disable=wrong-import-position,import-error
from u_boot_pylib import command
from u_boot_pylib import tout

# Check if gitlab module is available
try:
    import gitlab
    AVAILABLE = True
except ImportError:
    AVAILABLE = False


# Seconds to wait before each retry when GitLab does not yet know about the
# source branch of a new merge request, which happens just after a push
MR_RETRY_DELAYS = (1, 2, 4, 8)


class MrCreateError(Exception):
    """Exception for MR creation failures, used for testing

    This mirrors gitlab.exceptions.GitlabCreateError so tests don't need
    to import the gitlab module.
    """
    def __init__(self, response_code=None, message='', response_body=None):
        self.response_code = response_code
        self.error_message = message
        self.response_body = response_body
        super().__init__(message)


# Merge request info returned by get_pickman_mrs()
# Use defaults for new fields so existing code doesn't break
PickmanMr = namedtuple('PickmanMr', [
    'iid', 'title', 'web_url', 'source_branch', 'description',
    'has_conflicts', 'needs_rebase', 'pipeline_status', 'pipeline_id', 'sha'
], defaults=[False, False, None, None, None])

# Comment info returned by get_mr_comments()
MrComment = namedtuple('MrComment', [
    'id', 'author', 'body', 'created_at', 'resolvable', 'resolved'
])

# Pipeline info
PipelineInfo = namedtuple('PipelineInfo', ['id', 'status', 'web_url'])

# Failed job info from a pipeline
FailedJob = namedtuple('FailedJob',
                        ['id', 'name', 'stage', 'web_url', 'log_tail'])

# The jobs in a pipeline: the commit it runs on, its status and a dict of
# job name -> job status
PipelineJobs = namedtuple('PipelineJobs', ['sha', 'status', 'jobs'])


def check_available():
    """Check if the python-gitlab module is available

    Returns:
        bool: True if available, False otherwise
    """
    if not AVAILABLE:
        tout.error('python-gitlab module not available')
        tout.error('Install with: pip install python-gitlab')
        return False
    return True


CONFIG_FILE = os.path.expanduser('~/.config/pickman.conf')


def get_config_value(section, key):
    """Get a value from the pickman config file

    Args:
        section (str): Config section name
        key (str): Config key name

    Returns:
        str: Value or None if not found
    """
    if not os.path.exists(CONFIG_FILE):
        return None

    config = configparser.ConfigParser()
    config.read(CONFIG_FILE)

    try:
        return config.get(section, key)
    except (configparser.NoSectionError, configparser.NoOptionError):
        return None


def get_token():
    """Get GitLab API token from config file or environment

    Checks in order:
    1. Config file (~/.config/pickman.conf) [gitlab] token
    2. GITLAB_TOKEN environment variable
    3. GITLAB_API_TOKEN environment variable

    Returns:
        str: Token or None if not set
    """
    # Try config file first
    token = get_config_value('gitlab', 'token')
    if token:
        return token

    # Fall back to environment variables
    return os.environ.get('GITLAB_TOKEN') or os.environ.get('GITLAB_API_TOKEN')


def get_remote_url(remote):
    """Get the URL for a git remote

    Args:
        remote (str): Remote name

    Returns:
        str: Remote URL
    """
    return command.output('git', 'remote', 'get-url', remote).strip()


def parse_url(url):
    """Parse a GitLab URL to extract host and project path

    Args:
        url (str): Git remote URL (ssh or https)

    Returns:
        tuple: (host, proj_path) or (None, None) if not parseable

    Examples:
        - git@gitlab.com:group/project.git -> ('gitlab.com', 'group/project')
        - https://gitlab.com/group/project.git ->
          ('gitlab.com', 'group/project')
    """
    # SSH format: git@gitlab.com:group/project.git
    ssh_match = re.match(r'git@([^:]+):(.+?)(?:\.git)?$', url)
    if ssh_match:
        return ssh_match.group(1), ssh_match.group(2)

    # HTTPS format: https://gitlab.com/group/project.git
    https_match = re.match(r'https?://([^/]+)/(.+?)(?:\.git)?$', url)
    if https_match:
        return https_match.group(1), https_match.group(2)

    return None, None


def get_push_url(remote):
    """Get a push URL using the GitLab API token for authentication

    This allows pushing as the token owner (e.g., a bot account) rather than
    using the user's configured git credentials.

    Args:
        remote (str): Remote name

    Returns:
        str: HTTPS URL with embedded token, or None if not available
    """
    token = get_token()
    if not token:
        return None

    url = get_remote_url(remote)
    host, proj_path = parse_url(url)
    if not host or not proj_path:
        return None

    return f'https://oauth2:{token}@{host}/{proj_path}.git'


def check_push_head(branch):
    """Check that HEAD holds the work for a branch, so it can be pushed there

    pickman pushes HEAD rather than the branch itself, since an agent may
    leave its work on a new local branch named after it, such as
    'cherry-abc-v2' or 'cherry-abc-fix1'. A checkout left on another branch,
    or with a detached HEAD from a rebase which never finished, would send
    the wrong commits to the merge request.

    Args:
        branch (str): Branch to push to

    Returns:
        str: Description of the problem, or None if HEAD can be pushed
    """
    try:
        head = command.output('git', 'symbolic-ref', '--short', 'HEAD',
                              capture_stderr=True).strip()
    except command.CommandExc:
        return 'HEAD is detached, e.g. by a rebase which has not finished'
    if head == branch or head.startswith(f'{branch}-'):
        return None
    return f"HEAD is on '{head}'"


def push_branch(remote, branch, force=False, skip_ci=True):
    """Push a branch to a remote

    Uses the GitLab API token for authentication if available, so the push
    comes from the token owner (e.g., a bot account) rather than the user's
    configured git credentials.

    Args:
        remote (str): Remote name
        branch (str): Branch name
        force (bool): Force push (overwrite remote branch)
        skip_ci (bool): Skip CI pipeline (default True for new MRs where
            MR pipeline runs automatically; set False for updates that
            need pipeline verification)

    Returns:
        bool: True on success

    Raises:
        command.CommandExc: If the push fails, or HEAD does not hold the work
            for the branch (see check_push_head())
    """
    try:
        problem = check_push_head(branch)
        if problem:
            raise command.CommandExc(
                f"Refusing to push to '{branch}': {problem}", None)

        # Use token-authenticated URL if available
        push_url = get_push_url(remote)
        push_target = push_url if push_url else remote

        # When using --force-with-lease with an HTTPS URL (not remote name),
        # git can't find tracking refs automatically. Fetch and update the
        # tracking ref explicitly so we can pass the expected value.
        remote_oid = None
        if force and push_url:
            try:
                command.output(
                    'git', 'fetch', remote,
                    f'+refs/heads/{branch}:'
                    f'refs/remotes/{remote}/{branch}')
                remote_oid = command.output(
                    'git', 'rev-parse',
                    f'refs/remotes/{remote}/{branch}').strip()
            except command.CommandExc:
                pass  # Branch doesn't exist on remote

        # Only track a named remote: tracking the token URL would write the
        # token into .git/config, where tools such as buildman print it
        args = ['git', 'push'] + ([] if push_url else ['-u'])
        if skip_ci:
            args.extend(['-o', 'ci.skip'])
        if force:
            if remote_oid:
                args.append(
                    f'--force-with-lease={branch}:{remote_oid}')
            else:
                args.append('--force')
        args.extend([push_target, f'HEAD:{branch}'])
        command.output(*args)
        return True
    except command.CommandExc as exc:
        tout.error(f'Failed to push branch: {exc}')
        raise


# pylint: disable=too-many-arguments
# How long to wait for GitLab to answer, in seconds. Without a limit, a
# server which stops answering part way through a reply blocks the poll
# forever
TIMEOUT = 120

# Attempts at creating a merge request once its branch is pushed, and the
# number of seconds to wait between them
MR_TRIES = 3
MR_RETRY_SECS = 30

# Most of GitLab's reply to an error to show, in characters
ERROR_REPLY_MAX = 1000


def connect(host, token):
    """Connect to a GitLab server

    Args:
        host (str): GitLab host
        token (str): GitLab API token

    Returns:
        gitlab.Gitlab: Connection whose requests give up with
            requests.exceptions.Timeout after TIMEOUT seconds
    """
    return gitlab.Gitlab(f'https://{host}', private_token=token,
                         timeout=TIMEOUT)


def describe_error(exc, token):
    """Describe a GitLab error, with its HTTP status and the reply

    The message alone often says little, e.g. 'Failed to create object', so
    show what GitLab actually sent back. The token is kept out of it.

    Args:
        exc (Exception): Error from python-gitlab, or MrCreateError
        token (str): GitLab API token, or None

    Returns:
        str: Description, e.g. "HTTP 500: Internal Server Error; reply: ..."
    """
    code = getattr(exc, 'response_code', None)
    msg = getattr(exc, 'error_message', None) or str(exc)
    text = f'HTTP {code}: {msg}' if code else str(msg)
    body = getattr(exc, 'response_body', None)
    if isinstance(body, bytes):
        body = body.decode('utf-8', errors='replace')
    if body:
        text += f'; reply: {body[:ERROR_REPLY_MAX]}'
    if token:
        text = text.replace(token, '<token>')
    return re.sub(r'(https?://)[^/@\s]+@', r'\1<auth>@', text)


def _source_branch_missing(exc):
    """Check whether an MR-creation error says the source branch is missing

    GitLab gives this error if the merge request is created just after the
    branch is pushed, before GitLab has finished processing the push.

    Args:
        exc (Exception): Error from creating the merge request

    Returns:
        bool: True if the error is a 400 saying the source branch does not
        exist
    """
    return exc.response_code == 400 and 'source_branch' in str(exc)


def create_mr(host, proj_path, source, target, title, desc=''):
    """Create a merge request via GitLab API

    If GitLab does not know about the source branch yet, which can happen
    just after it is pushed, this waits and tries again a few times.

    Args:
        host (str): GitLab host
        proj_path (str): Project path (e.g., 'group/project')
        source (str): Source branch name
        target (str): Target branch name
        title (str): MR title
        desc (str): MR description

    Returns:
        str: MR URL on success, None on failure
    """
    if not check_available():
        return None

    token = get_token()
    if not token:
        tout.error('GITLAB_TOKEN environment variable not set')
        return None

    try:
        glab = connect(host, token)
        project = glab.projects.get(proj_path)

        for delay in MR_RETRY_DELAYS + (None,):
            try:
                merge_req = project.mergerequests.create({
                    'source_branch': source,
                    'target_branch': target,
                    'title': title,
                    'description': desc,
                    'remove_source_branch': False,
                })
                return merge_req.web_url
            except (gitlab.exceptions.GitlabCreateError,
                    MrCreateError) as exc:
                if delay is None or not _source_branch_missing(exc):
                    raise
                tout.info(f'GitLab does not see branch {source} yet; '
                          f'retrying in {delay}s')
                time.sleep(delay)
    except (gitlab.exceptions.GitlabCreateError, MrCreateError) as exc:
        # 409 means MR already exists for this source branch
        if exc.response_code == 409:
            mrs = project.mergerequests.list(
                source_branch=source, state='opened')
            if mrs:
                tout.info(f'MR already exists: {mrs[0].web_url}')
                return mrs[0].web_url
        tout.error(f'GitLab API error: {describe_error(exc, token)}')
        return None
    except gitlab.exceptions.GitlabError as exc:
        tout.error(f'GitLab API error: {describe_error(exc, token)}')
        return None


# pylint: disable=too-many-locals
def get_pickman_mrs(remote, state='opened'):
    """Get merge requests created by pickman

    Args:
        remote (str): Remote name
        state (str): MR state ('opened', 'merged', 'closed', 'all')

    Returns:
        list: List of PickmanMr tuples, or None on failure
    """
    if not check_available():
        return None

    token = get_token()
    if not token:
        tout.error('GITLAB_TOKEN environment variable not set')
        return None

    remote_url = get_remote_url(remote)
    host, proj_path = parse_url(remote_url)

    if not host or not proj_path:
        tout.error(f"Could not parse GitLab URL from remote '{remote}'")
        return None

    try:
        glab = connect(host, token)
        project = glab.projects.get(proj_path)

        # Sort by created_at ascending so oldest MRs are processed first
        mrs = project.mergerequests.list(state=state, order_by='created_at',
                                         sort='asc', get_all=True)
        pickman_mrs = []
        for merge_req in mrs:
            if '[pickman]' in merge_req.title:
                needs_rebase = False
                has_conflicts = False

                # For open MRs, fetch full details since list() doesn't
                # include accurate merge status fields
                pipeline_status = None
                pipeline_id = None
                sha = None

                if state == 'opened':
                    full_mr = project.mergerequests.get(merge_req.iid)
                    has_conflicts = getattr(full_mr, 'has_conflicts', False)
                    sha = getattr(full_mr, 'sha', None)

                    # Check merge status - detailed_merge_status is newer API
                    detailed_status = getattr(full_mr,
                                              'detailed_merge_status', '')
                    needs_rebase = detailed_status == 'need_rebase'
                    # Also check diverged_commits_count as fallback
                    if not needs_rebase:
                        diverged = getattr(full_mr, 'diverged_commits_count', 0)
                        needs_rebase = diverged and diverged > 0

                    # Extract pipeline info from head_pipeline
                    head_pipeline = getattr(full_mr, 'head_pipeline', None)
                    if head_pipeline:
                        pipeline_status = head_pipeline.get('status')
                        pipeline_id = head_pipeline.get('id')

                pickman_mrs.append(PickmanMr(
                    iid=merge_req.iid,
                    title=merge_req.title,
                    web_url=merge_req.web_url,
                    source_branch=merge_req.source_branch,
                    description=merge_req.description or '',
                    has_conflicts=has_conflicts,
                    needs_rebase=needs_rebase,
                    pipeline_status=pipeline_status,
                    pipeline_id=pipeline_id,
                    sha=sha,
                ))
        return pickman_mrs
    except gitlab.exceptions.GitlabError as exc:
        tout.error(f'GitLab API error: {exc}')
        return None


def get_open_pickman_mrs(remote):
    """Get open merge requests created by pickman

    Args:
        remote (str): Remote name

    Returns:
        list: List of dicts with 'iid', 'title', 'web_url', 'source_branch'
            keys,
              or None on failure
    """
    return get_pickman_mrs(remote, state='opened')


def get_merged_pickman_mrs(remote):
    """Get merged merge requests created by pickman

    Args:
        remote (str): Remote name

    Returns:
        list: List of dicts with 'iid', 'title', 'web_url', 'source_branch',
              'description' keys, or None on failure
    """
    return get_pickman_mrs(remote, state='merged')


def get_mr_comments(remote, mr_iid):
    """Get human comments on a merge request (excluding bot/system notes)

    Args:
        remote (str): Remote name
        mr_iid (int): Merge request IID

    Returns:
        list: List of MrComment tuples, or None on failure
    """
    if not check_available():
        return None

    token = get_token()
    if not token:
        tout.error('GITLAB_TOKEN environment variable not set')
        return None

    remote_url = get_remote_url(remote)
    host, proj_path = parse_url(remote_url)

    if not host or not proj_path:
        return None

    try:
        glab = connect(host, token)
        glab.auth()
        project = glab.projects.get(proj_path)
        merge_req = project.mergerequests.get(mr_iid)

        comments = []
        for note in merge_req.notes.list(get_all=True):
            # Skip system notes (merge status, etc.) and pickman's own notes,
            # which report what it did: taking one as a review comment would
            # start another review, and so another note, without end
            if note.system or note.author['id'] == glab.user.id:
                continue
            comments.append(MrComment(
                id=note.id,
                author=note.author['username'],
                body=note.body,
                created_at=note.created_at,
                resolvable=getattr(note, 'resolvable', False),
                resolved=getattr(note, 'resolved', False),
            ))
        return comments
    except gitlab.exceptions.GitlabError as exc:
        tout.error(f'GitLab API error: {exc}')
        return None


def get_failed_jobs(remote, pipeline_id, max_log_lines=200):
    """Get failed jobs from a pipeline

    Args:
        remote (str): Remote name
        pipeline_id (int): Pipeline ID
        max_log_lines (int): Maximum log lines to fetch per job

    Returns:
        list: List of FailedJob tuples, or None on failure
    """
    if not check_available():
        return None

    token = get_token()
    if not token:
        tout.error('GITLAB_TOKEN environment variable not set')
        return None

    remote_url = get_remote_url(remote)
    host, proj_path = parse_url(remote_url)

    if not host or not proj_path:
        return None

    try:
        glab = connect(host, token)
        project = glab.projects.get(proj_path)
        pipeline = project.pipelines.get(pipeline_id)
        jobs = pipeline.jobs.list(scope='failed', get_all=True)

        failed_jobs = []
        for job in jobs:
            # Fetch full job to get trace
            full_job = project.jobs.get(job.id)
            try:
                trace = full_job.trace().decode('utf-8', errors='replace')
                trace = trace.replace('\0', '')
                lines = trace.splitlines()
                log_tail = '\n'.join(lines[-max_log_lines:])
            except (AttributeError, gitlab.exceptions.GitlabError):
                log_tail = ''

            failed_jobs.append(FailedJob(
                id=job.id,
                name=job.name,
                stage=job.stage,
                web_url=job.web_url,
                log_tail=log_tail,
            ))
        return failed_jobs
    except gitlab.exceptions.GitlabError as exc:
        tout.error(f'GitLab API error: {exc}')
        return None


def mr_iid_of_ref(ref):
    """Get the merge request which a pipeline ref belongs to

    Args:
        ref (str): Pipeline ref, e.g. 'refs/merge-requests/42/head'

    Returns:
        int: Merge request IID, or None if the ref is not a merge request's
    """
    match = re.match(r'refs/merge-requests/(\d+)/', ref or '')
    return int(match.group(1)) if match else None


def get_shared_failures(remote, mr_iid, job_names, min_mrs=2, days=2,
                        max_pipelines=40):
    """Find which jobs also fail in other merge requests' pipelines

    Some jobs fail whatever a merge request changes, e.g. when a lab board is
    broken. Such a failure is no reason to change the series, and a new
    pipeline would only fail again. Look at the newest finished pipeline of
    each other merge request in the last few days and report the jobs which
    fail in enough of them.

    Args:
        remote (str): Remote name
        mr_iid (int): Merge request whose failures are being checked
        job_names (list of str): Names of the jobs which failed
        min_mrs (int): How many other merge requests a job must fail in
        days (int): How far back to look
        max_pipelines (int): Most pipelines to look at

    Returns:
        dict: Job name -> sorted list of IIDs of the other merge requests
            where it fails, holding only the jobs which fail in at least
            min_mrs of them; empty if none do or the pipelines cannot be read
    """
    if not job_names or not check_available():
        return {}
    token = get_token()
    if not token:
        return {}
    host, proj_path = parse_url(get_remote_url(remote))
    if not host or not proj_path:
        return {}

    since = (datetime.now(timezone.utc) - timedelta(days=days)).isoformat()
    failed_in = {name: set() for name in job_names}
    try:
        glab = connect(host, token)
        project = glab.projects.get(proj_path)
        seen = set()
        for pipe in project.pipelines.list(
                source='merge_request_event', updated_after=since,
                order_by='id', sort='desc', per_page=max_pipelines,
                get_all=False):
            iid = mr_iid_of_ref(pipe.ref)
            if iid in (None, mr_iid) or iid in seen:
                continue
            if pipe.status not in ('success', 'failed'):
                continue
            seen.add(iid)
            if pipe.status == 'success':
                continue
            for job in pipe.jobs.list(scope='failed', get_all=True):
                if job.name in failed_in:
                    failed_in[job.name].add(iid)
    except gitlab.exceptions.GitlabError as exc:
        tout.warning(f'Could not check other pipelines: {exc}')
        return {}
    return {name: sorted(iids) for name, iids in failed_in.items()
            if len(iids) >= min_mrs}


def reply_to_mr(remote, mr_iid, message):
    """Post a reply to a merge request

    Args:
        remote (str): Remote name
        mr_iid (int): Merge request IID
        message (str): Reply message

    Returns:
        bool: True on success
    """
    if not check_available():
        return False

    token = get_token()
    if not token:
        tout.error('GITLAB_TOKEN environment variable not set')
        return False

    remote_url = get_remote_url(remote)
    host, proj_path = parse_url(remote_url)

    if not host or not proj_path:
        return False

    try:
        glab = connect(host, token)
        project = glab.projects.get(proj_path)
        merge_req = project.mergerequests.get(mr_iid)
        merge_req.notes.create({'body': message})
        return True
    except gitlab.exceptions.GitlabError as exc:
        tout.error(f'GitLab API error: {exc}')
        return False


def update_mr_desc(remote, mr_iid, desc):
    """Update a merge request's description

    Args:
        remote (str): Remote name
        mr_iid (int): Merge request IID
        desc (str): New description

    Returns:
        bool: True on success
    """
    if not check_available():
        return False

    token = get_token()
    if not token:
        tout.error('GITLAB_TOKEN environment variable not set')
        return False

    remote_url = get_remote_url(remote)
    host, proj_path = parse_url(remote_url)

    if not host or not proj_path:
        return False

    try:
        glab = connect(host, token)
        project = glab.projects.get(proj_path)
        merge_req = project.mergerequests.get(mr_iid)
        merge_req.description = desc
        merge_req.save()
        return True
    except gitlab.exceptions.GitlabError as exc:
        tout.error(f'GitLab API error: {exc}')
        return False


def update_mr_title(remote, mr_iid, title):
    """Update a merge request's title

    Args:
        remote (str): Remote name
        mr_iid (int): Merge request IID
        title (str): New title

    Returns:
        bool: True on success
    """
    if not check_available():
        return False

    token = get_token()
    if not token:
        tout.error('GITLAB_TOKEN environment variable not set')
        return False

    remote_url = get_remote_url(remote)
    host, proj_path = parse_url(remote_url)

    if not host or not proj_path:
        return False

    try:
        glab = connect(host, token)
        project = glab.projects.get(proj_path)
        merge_req = project.mergerequests.get(mr_iid)
        merge_req.title = title
        merge_req.save()
        return True
    except gitlab.exceptions.GitlabError as exc:
        tout.error(f'GitLab API error: {exc}')
        return False


# A merge request URL ends in its iid, e.g. .../-/merge_requests/42
RE_MR_IID = re.compile(r'/merge_requests/(\d+)')


def pipeline_state(project, pipeline_id):
    """Get the status of a pipeline and whether it holds any jobs

    Args:
        project: python-gitlab project object
        pipeline_id (int): Pipeline ID

    Return:
        tuple: (status, has_jobs), or (None, False) if the pipeline cannot be
            read
    """
    try:
        pipeline = project.pipelines.get(pipeline_id)
        # One page is enough to tell whether there are any jobs at all
        has_jobs = bool(pipeline.jobs.list(get_all=False))
        return pipeline.status, has_jobs
    except Exception as exc:  # pylint: disable=broad-except
        tout.warning(f'Could not read pipeline {pipeline_id}: {exc}')
        return None, False


def is_mr_pipeline(pipeline):
    """Check whether a pipeline is a merge request's own

    A merge request's pipeline list also holds the pipelines for pushes of
    its source branch which share its commit. pickman pushes a new branch
    with ci.skip, leaving a skipped pipeline with no jobs, since the merge
    request runs its own.

    Args:
        pipeline: python-gitlab pipeline object from a merge request

    Return:
        bool: True if the pipeline runs on the merge request's ref
    """
    return str(getattr(pipeline, 'ref', '')).startswith('refs/merge-requests/')


def ensure_mr_pipeline(remote, mr_iid, tries=12, delay=10):
    """Make sure a merge request has a pipeline which will actually run

    A merge request's pipeline can end up holding no jobs at all, so that it
    looks green while having run nothing.  That is a bad way to fail, so
    check for it and trigger a fresh pipeline when it happens. Only the
    merge request's own pipelines count: the skipped one from pushing the
    branch is expected to be empty, and GitLab may take a minute or more to
    create the merge request's pipeline after it. If none appears, trigger
    one.

    Only a pipeline which has finished with the status 'skipped' counts as
    empty.  A pipeline is set up before its jobs appear, so a new one can
    briefly list none, and a pipeline triggered here is just as new when it
    is next looked at.  Taking either as empty starts another full pipeline,
    and would do so on every look.  For the same reason a pipeline is
    triggered at most once.

    The merge request can have several pipelines for its head commit: when
    the ci.skip push of the branch is processed after the merge request is
    created, a skipped pipeline lands on top of the one which runs.  So all
    of them are looked at, and a pipeline is triggered only if each one is
    skipped and empty.  Otherwise two full pipelines run at once, sharing
    the lab's boards.

    Args:
        remote (str): Remote name
        mr_iid (int): Merge request IID
        tries (int): How many times to look for a pipeline appearing
        delay (int): Seconds to wait between looks

    Return:
        bool: True if the merge request ends up with a pipeline which has
            jobs, False if that could not be arranged
    """
    if not check_available():
        return False
    token = get_token()
    if not token:
        return False
    host, proj_path = parse_url(get_remote_url(remote))
    if not host or not proj_path:
        return False

    try:
        glab = connect(host, token)
        project = glab.projects.get(proj_path)
        merge_req = project.mergerequests.get(mr_iid)

        seen = False
        triggered = False
        for attempt in range(tries):
            pipelines = [pipe for pipe in
                         merge_req.pipelines.list(get_all=False)
                         if is_mr_pipeline(pipe) and
                         pipe.sha == merge_req.sha]
            if pipelines:
                seen = True
                newest = pipelines[0].id
                states = [pipeline_state(project, pipe.id)
                          for pipe in pipelines]
                if any(has_jobs for _, has_jobs in states):
                    return True
                if (all(status == 'skipped' for status, _ in states) and
                        not triggered):
                    tout.warning(
                        f'MR !{mr_iid}: pipeline {newest} was skipped with '
                        'no jobs, so nothing would run - triggering another')
                    merge_req.pipelines.create({})
                    triggered = True
                # Otherwise it is still being set up, so look again shortly
            if attempt < tries - 1:
                time.sleep(delay)
        if not seen:
            tout.warning(f'MR !{mr_iid}: no pipeline after {tries * delay} '
                         'seconds - triggering one; check it by hand')
            merge_req.pipelines.create({})
            return False
        tout.warning(f'MR !{mr_iid}: no pipeline with jobs after '
                     f'{tries} tries; check it by hand')
        return False
    except Exception as exc:  # pylint: disable=broad-except
        tout.warning(f'Could not check the pipeline for MR !{mr_iid}: {exc}')
        return False


def get_project(remote):
    """Get the GitLab project which a remote points to

    Args:
        remote (str): Remote name

    Returns:
        python-gitlab project, or None if there is no module, token or
            usable URL

    Raises:
        gitlab.exceptions.GitlabError: if the project cannot be read
    """
    if not check_available():
        return None
    token = get_token()
    if not token:
        return None
    host, proj_path = parse_url(get_remote_url(remote))
    if not host or not proj_path:
        return None
    glab = connect(host, token)
    return glab.projects.get(proj_path)


def get_mr_approvers(remote, mr_iid):
    """Get the users who have approved a merge request

    Args:
        remote (str): Remote name
        mr_iid (int): Merge request IID

    Returns:
        list of str: Username of each approver, or None if the approvals
            cannot be read
    """
    try:
        project = get_project(remote)
        if not project:
            return None
        merge_req = project.mergerequests.get(mr_iid, lazy=True)
        approvals = merge_req.approvals.get()
        return [item['user']['username'] for item in approvals.approved_by]
    except gitlab.exceptions.GitlabError as exc:
        tout.error(f'GitLab API error: {exc}')
        return None


def get_pipeline_jobs(remote, pipeline_id):
    """Get the status of each job in a pipeline

    Only the latest run of a retried job is included.

    Args:
        remote (str): Remote name
        pipeline_id (int): Pipeline ID

    Returns:
        PipelineJobs: the pipeline's jobs, or None if it cannot be read
    """
    try:
        project = get_project(remote)
        if not project:
            return None
        pipeline = project.pipelines.get(pipeline_id)
        jobs = {job.name: job.status
                for job in pipeline.jobs.list(get_all=True)}
        return PipelineJobs(pipeline.sha, pipeline.status, jobs)
    except gitlab.exceptions.GitlabError as exc:
        tout.warning(f'Could not read pipeline {pipeline_id}: {exc}')
        return None


def get_last_pipeline(remote, mr_iid):
    """Get the newest pipeline for a merge request which was not skipped

    A push with ci.skip leaves a skipped pipeline, which says nothing about
    the merge request, so the head pipeline may not be the one which last
    ran. The list includes pipelines started on the branch, such as those
    which pickman used to start to run only some jobs.

    Args:
        remote (str): Remote name
        mr_iid (int): Merge request IID

    Returns:
        tuple: (pipeline_id, status), or None if no pipeline has run or the
            pipelines cannot be read
    """
    try:
        project = get_project(remote)
        if not project:
            return None
        pipelines = [pipe for pipe in
                     project.mergerequests.get(mr_iid).pipelines.list(
                         get_all=True)
                     if pipe.status != 'skipped']
        if not pipelines:
            return None
        newest = max(pipelines, key=lambda pipe: pipe.id)
        return newest.id, newest.status
    except gitlab.exceptions.GitlabError as exc:
        tout.warning(f'MR !{mr_iid}: could not read its pipelines: {exc}')
        return None


def get_busy_pipelines(remote, mr_iid, busy):
    """Get the pipelines for a merge request which have yet to finish

    Args:
        remote (str): Remote name
        mr_iid (int): Merge request IID
        busy (tuple of str): Statuses which mean that a pipeline has yet to
            finish

    Returns:
        list of int: IDs of those pipelines, oldest first; empty if there
            are none or the pipelines cannot be read
    """
    try:
        project = get_project(remote)
        if not project:
            return []
        return sorted(pipe.id for pipe in
                      project.mergerequests.get(mr_iid).pipelines.list(
                          get_all=True)
                      if pipe.status in busy)
    except gitlab.exceptions.GitlabError as exc:
        tout.warning(f'MR !{mr_iid}: could not read its pipelines: {exc}')
        return []


def cancel_pipeline(remote, pipeline_id):
    """Cancel a pipeline

    Args:
        remote (str): Remote name
        pipeline_id (int): Pipeline ID

    Returns:
        bool: True if the pipeline is cancelled
    """
    try:
        project = get_project(remote)
        if not project:
            return False
        project.pipelines.get(pipeline_id, lazy=True).cancel()
        return True
    except gitlab.exceptions.GitlabError as exc:
        tout.warning(f'Could not cancel pipeline {pipeline_id}: {exc}')
        return False


def push_and_create_mr(remote, branch, target, title, desc=''):
    """Push a branch and create a merge request

    Args:
        remote (str): Remote name
        branch (str): Branch to push
        target (str): Target branch for MR
        title (str): MR title
        desc (str): MR description

    Returns:
        str: MR URL on success, None on failure
    """
    # Get remote URL and parse it
    remote_url = get_remote_url(remote)
    host, proj_path = parse_url(remote_url)

    if not host or not proj_path:
        tout.error(f"Could not parse GitLab URL from remote '{remote}': "
                   f'{remote_url}')
        return None

    tout.info(f'Pushing {branch} to {remote}...')
    try:
        push_branch(remote, branch, force=True)
    except command.CommandExc:
        return None

    # The branch is on the remote by now, so a failure here leaves it with
    # no merge request. GitLab's problem may well pass, so try again
    tout.info(f'Creating merge request to {target}...')
    for attempt in range(MR_TRIES):
        if attempt:
            tout.warning(f'Cannot create the merge request, so trying again '
                         f'in {MR_RETRY_SECS} seconds')
            time.sleep(MR_RETRY_SECS)
        mr_url = create_mr(host, proj_path, branch, target, title, desc)
        if mr_url:
            break

    if mr_url:
        tout.info(f'Merge request created: {mr_url}')
        # The branch was pushed a moment ago, so the pipeline may have been
        # made before the ref was visible and hold no jobs at all
        match = RE_MR_IID.search(mr_url)
        if match:
            ensure_mr_pipeline(remote, int(match.group(1)))

    return mr_url


# Access level constants from GitLab
ACCESS_LEVELS = {
    0: 'No access',
    5: 'Minimal access',
    10: 'Guest',
    20: 'Reporter',
    30: 'Developer',
    40: 'Maintainer',
    50: 'Owner',
}

# Permission info returned by check_permissions()
PermissionInfo = namedtuple('PermissionInfo', [
    'user', 'user_id', 'access_level', 'access_name',
    'can_push', 'can_create_mr', 'can_merge', 'project', 'host'
])


def check_permissions(remote):  # pylint: disable=too-many-return-statements
    """Check GitLab permissions for the current token

    Args:
        remote (str): Remote name

    Returns:
        PermissionInfo: Permission info, or None on failure
    """
    if not check_available():
        return None

    token = get_token()
    if not token:
        tout.error('No GitLab token configured')
        tout.error('Set token in ~/.config/pickman.conf or '
                   'GITLAB_TOKEN env var')
        return None

    remote_url = get_remote_url(remote)
    host, proj_path = parse_url(remote_url)

    if not host or not proj_path:
        tout.error(f"Could not parse GitLab URL from remote '{remote}'")
        return None

    try:
        glab = connect(host, token)
        glab.auth()
        user = glab.user

        project = glab.projects.get(proj_path)

        # Get user's access level in this project
        access_level = 0
        try:
            # Try to get the member directly
            member = project.members.get(user.id)
            access_level = member.access_level
        except gitlab.exceptions.GitlabGetError:
            # User might have inherited access from a group
            try:
                member = project.members_all.get(user.id)
                access_level = member.access_level
            except gitlab.exceptions.GitlabGetError:
                pass

        access_name = ACCESS_LEVELS.get(access_level,
                                         f'Unknown ({access_level})')

        return PermissionInfo(
            user=user.username,
            user_id=user.id,
            access_level=access_level,
            access_name=access_name,
            can_push=access_level >= 30,  # Developer or higher
            can_create_mr=access_level >= 30,  # Developer or higher
            can_merge=access_level >= 40,  # Maintainer or higher
            project=proj_path,
            host=host,
        )
    except gitlab.exceptions.GitlabAuthenticationError as exc:
        tout.error(f'Authentication failed: {exc}')
        return None
    except gitlab.exceptions.GitlabGetError as exc:
        tout.error(f'Could not access project: {exc}')
        return None
    except gitlab.exceptions.GitlabError as exc:
        tout.error(f'GitLab API error: {exc}')
        return None
