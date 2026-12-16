.. SPDX-License-Identifier: GPL-2.0+
..
.. Copyright 2025 Canonical Ltd.
.. Written by Simon Glass <simon.glass@canonical.com>

Pickman - Cherry-pick Manager
=============================

Pickman is a tool to help manage cherry-picking commits between branches.

Workflow
--------

The typical workflow for using pickman is:

1. **Setup**: Add a source branch to track with ``add-source``. This records the
   starting point (merge-base) for cherry-picking.

2. **Cherry-pick**: Run ``apply -p`` to cherry-pick the next set of commits (up
   to the next merge commit) and create a GitLab MR. A Claude agent handles the
   cherry-picks automatically, resolving simple conflicts.

3. **Review**: Once the MR is reviewed and merged, run ``commit-source`` to
   update the database with the last processed commit.

4. **Repeat**: Go back to step 2 until all commits are cherry-picked.

For fully automated workflows, use ``poll`` which runs ``step`` in a loop. The
``step`` command handles the complete cycle automatically:

- Detects merged MRs and updates the database (no manual ``commit-source``)
- Processes review comments on open MRs using Claude agent
- Creates new MRs when none are pending

This allows hands-off operation: just run ``poll`` and approve/merge MRs in
GitLab as they come in.

For ad-hoc cherry-picks without tracking, use the ``pick`` command. This
supports commit ranges (``hash1..hash2``) or merge commits, and doesn't require
a registered source branch. See `Ad-hoc Cherry-picking`_ for details.

Commit Selection
----------------

When pickman creates an MR, it groups commits into logical sets based on merge
commits in the source branch. Understanding this helps predict what will be
included in each MR.

**Algorithm**

1. **Start from the last processed commit**: Pickman reads from its database the
   hash of the last commit that was successfully cherry-picked from the source
   branch.

2. **Find the next merge on first-parent chain**: Walking forward from the last
   processed commit along the first-parent chain (``git log --first-parent``),
   pickman finds the next merge commit. The first-parent chain represents the
   mainline history of the branch.

3. **Include all commits up to that merge**: Using ``git log`` (without
   ``--first-parent``), pickman collects ALL commits between the last processed
   commit and the merge commit. This includes:

   - Commits on the mainline leading up to the merge
   - Commits brought in by the merge (from the merged branch)
   - The merge commit itself

**Example**

Consider this history on the source branch::

    * 5c8ef70 Merge tag 'xilinx-for-v2025.01-rc5-v2'
    |\
    | * 1b70b6c common: memtop: Fix the return type
    |/
    * c06705a Makefile: Match the full path to ccache
    * 0b7f4c7 imx: Fix usable memory ranges
    * ff1d5d8 Revert "configs: JH7110: enable EFI_LOADER"
    * d701c6a net: lwip: check if network device is available
    * b6691d0 net: lwip: do not return CMD_RET_USAGE
    * 9378307 binman: Regenerate tools/binman/entries.rst  <-- last processed

If the database shows ``9378307`` as the last processed commit, pickman will:

1. Walk first-parent from ``9378307`` and find merge ``5c8ef70``
2. Collect all commits in ``9378307..5c8ef70``:

   - ``b6691d0`` net: lwip: do not return CMD_RET_USAGE
   - ``d701c6a`` net: lwip: check if network device is available
   - ``ff1d5d8`` Revert "configs: JH7110..."
   - ``0b7f4c7`` imx: Fix usable memory ranges
   - ``c06705a`` Makefile: Match the full path to ccache
   - ``1b70b6c`` common: memtop: Fix the return type (from xilinx branch)
   - ``5c8ef70`` Merge tag 'xilinx-for-v2025.01-rc5-v2'

The resulting MR contains 7 commits. The branch name is derived from the first
commit's short hash: ``cherry-b6691d0``.

**Why merge-based grouping?**

Merge commits typically represent logical units of work (e.g., a pull request
or a subsystem update). By stopping at each merge, pickman:

- Keeps MRs focused and reviewable
- Preserves the original grouping from upstream
- Makes it easier to identify and skip problematic sets

**No merge found**

If there are no merge commits between the last processed commit and the branch
tip, pickman includes all remaining commits in a single set. This is noted in
the output as "no merge found".

Subtree Merge Handling
----------------------

The source branch may contain subtree merges that update vendored trees such as
``dts/upstream``, ``lib/mbedtls/external/mbedtls`` or ``lib/lwip/lwip``. These
appear as a pair of commits on the first-parent chain:

1. ``Squashed 'dts/upstream/' changes from <old>..<new>`` (the actual file
   changes)
2. ``Subtree merge tag '<tag>' of <repo> into dts/upstream`` (the merge commit
   joining histories)

These commits cannot be cherry-picked. Pickman detects them automatically by
matching the merge subject against the pattern
``Subtree merge tag '<tag>' of ... into <path>``. When a subtree merge is found,
pickman:

1. Fetches the remote and starts a new branch from its target (e.g.
   ``ci/master``), not from the local target branch, which may be out of date
2. Runs ``./tools/update-subtree.sh pull <name> <tag>`` to apply the update
3. Pushes the branch and creates an MR (if ``--push`` is active)
4. Records both the squash and merge commits as 'applied' in the database
5. Advances the source position past the merge and continues with the next batch

Upstream often commits a few patches directly to its main branch just before a
subtree merge, so they are on the first-parent chain but not inside any merge.
Pickman takes these first, as a batch of their own, and handles the subtree
merge once they are done.

This is works without manual intervention. The currently supported subtrees are:

=================================  ===========
Path                               Name
=================================  ===========
``dts/upstream``                   ``dts``
``lib/mbedtls/external/mbedtls``   ``mbedtls``
``lib/lwip/lwip``                  ``lwip``
=================================  ===========

The MR is titled '[pickman]' followed by the subject of the merge, like the
MRs for cherry-picks, so pickman looks after it in the same way: it handles
review comments, rebases it and tries to fix pipeline failures.

A subtree update cannot be rebased either: rebasing drops the merge and replays
the squash commit, whose files are at the top level of the subtree's repo, onto
the top level of U-Boot. So when an MR for a subtree update needs rebasing,
whether to fix its pipeline or because it has conflicts, pickman starts its
branch again from the target and runs ``update-subtree.sh`` once more.

Tools Maintained Elsewhere
--------------------------

Some tools, such as binman and buildman, are now maintained as separate
projects rather than in the U-Boot tree. Upstream commits which change them
cannot be cherry-picked here, since the files are no longer present, so pickman
sends those changes to the projects instead.

Each project is listed in the config file (see `Requirements`_), with the
tool's directory in the U-Boot tree, a local clone of the project and where the
tool's files live in the project::

    [external:binman]
    path = tools/binman
    repo = ~/dev/binman
    dest = binman

    [external:buildman]
    path = tools/buildman
    repo = ~/dev/buildman
    dest = buildman

Optional ``remote`` and ``branch`` settings give the remote to push to
(default ``origin``) and the branch to work from and target (default
``master``).

Binman, buildman and dtoc have all moved out of the tree. If a set of commits
changes one of them and the config file has no section for it, pickman stops
before applying the set, rather than cherry-pick a change whose files are no
longer here.

Before cherry-picking a set of commits, pickman finds those which change a
listed project. For each project it:

1. Creates a branch named after the set (e.g. ``cherry-b6691d0``) in a
   temporary worktree of the clone, from the latest ``<remote>/<branch>``, so
   the clone's own checkout is not touched
2. Applies the part of each commit under the tool's directory with
   ``git am -3``, using the project's paths. A change which is already present
   is skipped. If a patch does not apply, the Claude agent finishes applying it
3. With ``--push``, pushes the branch and opens a pull request using the
   ``gh`` tool, which must be logged in. Otherwise the branch is left in the
   clone

One project may depend on another, as binman does on dtoc. Such a project
installs the other as a package, so it picks up the other's changes only from
a release. Pickman treats a project as depending on another when the
``requirements.txt`` file on its branch lists the package named in the other's
``pyproject.toml`` (or, failing that, the other project's name). When a set of
commits changes both, pickman ports the other project first, then opens the
pull request for the dependent one as a draft, with a note linking to the
other pull request. Once that is merged, release the other project and update
the requirement in the dependent project's ``requirements.txt`` and
``pyproject.toml``, before merging the draft.

The cherry-pick into the tree then drops the changes under these directories,
and the MR description links to the pull requests, marking any which are
drafts waiting for a release. If every change in the set
is in these projects, there is nothing to cherry-pick, so pickman creates no MR
and moves on to the next set.

To check that pickman can open a pull request in each project::

    ./tools/pickman/pickman check-external

For each project this checks that:

- the clone exists and its remote can be fetched, with the branch to target
- the remote is a GitHub repository which the ``gh`` user can push to
- ``gh`` opens pull requests for the clone in that repository. With several
  remotes, ``gh`` may pick another one, or refuse to choose; running
  ``gh repo set-default <owner>/<repo>`` in the clone fixes this

It also reports each tool which has moved out of the tree but has no section in
the config file. With ``--push``, ``apply`` (and so ``step`` and ``poll``) runs
the same checks on the projects which a set changes, and stops before recording
anything if one fails, so the set is tried again once the problem is fixed.

Skipping MRs
------------

During review, if a set of commits should be skipped (e.g., not applicable to
the target branch), a reviewer can comment:

- ``pickman skip``
- ``pickman: skip``
- ``@pickman skip``
- ``@pickman: skip``

Pickman will add ``[skipped]`` to the MR title. Skipped MRs:

- Are ignored when deciding whether to create new MRs
- Don't block the ``step`` or ``poll`` commands from proceeding
- Can be unskipped by commenting ``pickman unskip``

Already-Applied Detection
-------------------------

Sometimes commits have already been applied to the target branch through a
different path (e.g., directly merged or cherry-picked with different hashes).
Pickman detects this situation automatically in two ways.

**Pre-Cherry-Pick Detection**

Before starting cherry-picks, pickman checks for potentially already-applied
commits in the target branch. It looks first for a commit picked from the
upstream one, which says so in its ``(cherry picked from commit ...)`` line,
then for a commit with the same subject::

    git log --format="%h %s" --fixed-strings ci/master --grep="<subject>"

The subject must match exactly, since a search of the commit messages also
finds longer subjects, e.g. ``Prepare v2026.10`` finds ``Prepare
v2026.10-rc4``, as well as pickman's commits recording the cherry-picks, which
list the subjects in their bodies. Taking either as a match would let the
agent skip a commit which never arrived.

Commits that match are marked as "maybe already applied" and passed to the
Claude agent with the hash of the potentially matching commit. The agent then:

1. Compares the actual patch content between the original and found commits
2. Uses ``git show`` and ``diff`` to analyze the changes
3. Skips commits that are similar with only minor differences (line numbers,
   context, conflict resolutions)
4. Proceeds with commits that differ significantly in actual changes

**Fallback Detection**

If pre-detection missed something and the first cherry-pick fails with
conflicts, the agent performs the same subject search and patch comparison
process. If all commits in the set are verified as already applied, the agent:

1. Aborts the cherry-pick
2. Writes a signal file (``.pickman-signal``) with status ``already_applied``
3. Reports the situation

**What pickman does**

When pickman detects the ``already_applied`` signal or when the agent reports
pre-detected applied commits:

1. Marks all commits as 'skipped' in the database
2. Updates the source position to advance past these commits
3. Creates an MR with ``[skipped]`` prefix to record the attempt
4. The MR description explains that commits were already applied

This ensures:

- There's a record of what was attempted
- The source position advances so the next ``poll`` iteration processes new
  commits
- No manual intervention is required to continue
- False positives are minimized by comparing actual patch content

Drift from Upstream
-------------------

The downstream tree should differ from upstream only where a downstream commit
deliberately makes it so. Everything else which accumulates - a hunk mangled
while resolving a conflict, a hunk dropped from a cherry-pick, a hand-edit
which never made it into a commit of its own - is drift, and pickman can find
it and put it back.

Provenance provides the ground truth, so there is no list to maintain by hand.
Every commit added downstream since the trees diverged is one of two things:

- a cherry-pick, carrying a ``(cherry picked from commit ...)`` line, which
  should leave the tree matching upstream
- a downstream-original commit, which is the whole reason the tree is allowed
  to differ

A delta which no downstream-original commit accounts for is therefore drift.
The comparison is made against the upstream commit which the source is sitting
at, not the tip of upstream, since commits which have not been cherry-picked
yet are not drift.

To see what has crept in::

    ./tools/pickman/pickman drift us/master

    Comparing with upstream 5c7ff1b54071
      3162 file(s) differ from upstream
      6629 hunk(s) wanted, explained by downstream commits
      0 hunk(s) accepted by .pickman-diverge
      665 hunk(s) of drift in 466 file(s), 9% of divergence

The percentage is the drift as a share of every hunk which differs from
upstream: how much of the divergence is spurious rather than intended.

By default pickman blames the files which a downstream commit has touched, so
that it can tell drift inside them from the genuine downstream changes.  This
is accurate but takes a few minutes on a large tree; pass ``-s`` / ``--shallow``
for a quick estimate which instead takes any touched file as wanted in full.

A hunk which only removes lines is never called drift in a deep run. Blame can
say who wrote a line but not who deleted one, so reverting such a hunk might
resurrect code which a downstream commit meant to remove. Nothing is missed:
no downstream commit has touched a file classified without blame, so a deletion
there cannot be deliberate and is still caught.

The changes a merge commit makes belong to the commits it merges, so merges are
not counted as downstream-original. A conflict resolved in a merge rather than
in a commit therefore shows up as drift, which is usually the right answer.
Where it is not, record it in the accept file.

Accepting a Delta
~~~~~~~~~~~~~~~~~

Some deltas are intentional but have no commit to point to: an adaptation made
while resolving a conflict, say. These go in ``.pickman-diverge``, which is a
list of exceptions rather than an inventory of the whole divergence, so it
stays short::

    ./tools/pickman/pickman drift-accept README -m 'Keep our fix for line 1'

    README                            *             Keep our fix for line 1

The file is committed to the downstream tree, so the record travels with it and
a reviewer can see it. A delta may be accepted a whole file at a time (``*``),
a glob at a time (``arch/arm/dts/*.dtsi``), a directory at a time
(``test/hooks/``) or one hunk at a time, by passing the hunk's fingerprint to
``-u``. A fingerprint covers the content of a hunk and not its position, so it
survives the churn upstream causes; if the delta itself is later reworked, the
fingerprint changes and the hunk comes back for review, which is intended.

Reverting Drift
~~~~~~~~~~~~~~~

To put drift back to what upstream has::

    ./tools/pickman/pickman drift-fix us/master -c 3 -p

Pickman groups the drifted files by area of the tree, reverts the drift hunks
in each area (leaving alone any hunk in the same file which is wanted), commits
the result on a branch of its own and, with ``-p``, opens an MR for it. Working
an area at a time keeps each MR small enough to review and stops a CI failure
in one area from holding up the rest; ``-c`` says how many areas to do at once,
and running it again picks up where it left off.

Version Numbers
~~~~~~~~~~~~~~~

This tree has its own version numbers, so it never takes upstream's: the
``VERSION``, ``PATCHLEVEL``, ``SUBLEVEL`` and ``EXTRAVERSION`` lines at the top
of the ``Makefile``. After the commits are picked, and before the branch is
pushed, pickman puts this tree's lines back into each commit on the branch,
keeping the rest of the commit, e.g. the documentation which a ``Prepare
vX`` commit updates. A commit whose change to them is left out says so in a
note at the end of its message, and one with nothing else left is kept as an
empty commit. This also applies to ``pick`` and ``parked --retry``.

The drift report never counts a change to these lines as drift, and
``drift-fix`` never reverts it. An entry in ``.pickman-diverge`` would not
do, since the lines change with every upstream release, and so does the
fingerprint. A hunk which changes them along with other lines is looked at
without them, so reverting it keeps this tree's version.

Split Config
------------

The target may give each build phase (U-Boot proper and each xPL phase, such as
SPL) its own config, so that ``CONFIG_FOO`` means the value for the phase being
built. Pickman detects this from ``include/linux/kconfig.h``, which then no
longer defines ``CONFIG_IS_ENABLED()``. It reads the xPL phases from
``scripts/xpl_phases``, or assumes TPL, VPL and SPL if that file is missing,
so it knows the Kconfig prefix of each phase, e.g. ``SPL_``.

Commits from a source without a split config may still use the macros which
pick the phase's option: ``CONFIG_IS_ENABLED()``, ``CONFIG_VAL()``,
``CONFIG_IF_ENABLED_INT()``, ``config_opt_enabled()`` and the ``$(PHASE_)``,
``$(XPL_)``, ``$(SPL_)`` and ``$(SPL_TPL_)`` Makefile variables. These do not
exist in the target, so a commit which uses them fails to build.

There is a subtler problem too. In the source, ``CONFIG_IS_ENABLED(FOO)`` is
false in SPL when there is no ``CONFIG_SPL_FOO``, but in the target
``CONFIG_FOO`` takes U-Boot proper's value in SPL unless its Kconfig entry has
``phases ppl``. Converting the macro alone could therefore add code to SPL.

A few options are renamed in the target, since the old name would take each
phase's own value. ``CONFIG_TEXT_BASE`` is U-Boot proper's text base in every
phase in the source, but in the target it would be ``CONFIG_SPL_TEXT_BASE`` in
SPL, so the target calls it ``CONFIG_PPL_TEXT_BASE``. A commit which uses the
old name still builds for SPL, silently with the wrong address. Pickman takes
an option as renamed when the target has ``PPL_FOO`` in Kconfig but no
``FOO`` for U-Boot proper, and renames it in the code, Kconfig files and
defconfigs which a commit adds it to, but not in documentation, which keeps the
old names. A ``FOO`` entry whose ``phases`` line leaves out ``ppl`` does not
count, e.g. ``TEXT_BASE`` for the xPL phases, which is each phase's own text
base.

When the target has a split config, the cherry-pick agent is told to run
``split-check -f`` after each pick. This converts the macros in the lines the
commit adds, e.g. ``CONFIG_IS_ENABLED(FOO)`` becomes ``IS_ENABLED(CONFIG_FOO)``
and ``obj-$(CONFIG_$(PHASE_)FOO)`` becomes ``obj-$(CONFIG_FOO)``, renames
any renamed option, and adds ``phases ppl`` to the Kconfig entries of any option
which the source only enables in U-Boot proper. A commit which ends up with no changes is kept as an empty commit, since the
target already does what it intended. Documentation, and tools such as
``qconfig.py`` which parse the macros, are reported but left alone.

Once the agent finishes, pickman checks the branch again and puts anything still
needing attention in the MR description.

To check commits by hand::

    ./tools/pickman/pickman split-check                 # ci/master..HEAD
    ./tools/pickman/pickman split-check -f HEAD~1..HEAD

``-f`` updates the working tree, so commit the result with
``git commit -a --amend``.

Pipeline Fix
------------

When a CI pipeline fails on a pickman MR, the ``step`` and ``poll`` commands
can automatically diagnose and fix the failure using a Claude agent. This is
useful when cherry-picks introduce build or test failures that need minor
adjustments.

**How it works**

During each step, after processing review comments, pickman checks active MRs
for failed pipelines. For each failed pipeline:

1. Pickman fetches the failed job logs from GitLab
2. Pickman leaves out jobs where test/py gives up on the lab board ('Lab
   failure' or 'Lab timeout' in the log), jobs which cannot get the board
   since someone else holds its labgrid place, and jobs which also fail in
   the newest pipelines of at least two other MRs from the last two days,
   e.g. because a lab board is broken, since the series cannot be the
   cause. It lists them on the MR, with the reason test/py or labgrid gives
   for each lab failure, so that someone can look into the lab. It does not
   retry them. If no other failures remain, it stops there. A job which
   reaches GitLab's time limit is not counted as a lab failure, since the
   series may make the board hang. Nor is a job whose build of U-Boot fails
   or whose U-Boot stops before its prompt (e.g. 'build failed:' or 'Please
   RESET the board' in the log), unless the lab's disk is full. Only jobs in
   the lab stages ('sage-lab', 'sjg-lab' and 'sjg-lab-slow') are checked,
   since test/py prints the same 'Lab timeout' when a QEMU U-Boot does not
   reach its prompt, which the series may well cause
3. A Claude agent analyses the logs, diagnoses the root cause, and makes
   targeted fixes
4. The fix is pushed to the MR branch, triggering a new pipeline
5. The attempt is recorded in the database to avoid reprocessing

If any failures remain after step 2 and the MR's branch is behind its target
or has conflicts, pickman rebases it locally before step 3, since the failure
may come from the old base, and tells the agent to check first whether the
failure still happens. The rebase is pushed with the fix, so it is part of the
same attempt and needs no pipeline of its own; once the retry limit is reached,
the branch is not rebased either. Failures left out in step 2 are not a reason
to rebase, since the series is not their cause. Both sides add entries at the
end of ``.pickman-history``, so the rebase keeps the entries from both. If the rebase
stops on a conflict elsewhere, pickman aborts it and says on the MR which files
conflict, leaving the branch to be updated by hand.

If the agent changes nothing apart from ``.pickman-history``, e.g. because the
failure is transient or in the infrastructure, pickman does not push or run the
failed jobs again, since that would just retry them. It posts the agent's
diagnosis on the MR instead, and records the pipeline as dealt with, so a rebase
need not wait for a fix. This counts as an attempt, since the agent ran. A
rebase before the fix is not pushed either, since it brings in only the
target's changes, so pushing it by itself would just run the failed jobs again.

Pickman checks out the MR's branch before running the agent, so the result is
pushed to the right branch. If the branch on the remote has commits which the
local one lacks, e.g. because someone has pushed a fix by hand, pickman starts
again from the remote branch, carrying over any local commits which only add to
``.pickman-history``, so that it does not throw that work away when it pushes.
If a push fails, pickman says so on the MR and carries on with the other MRs;
the error itself goes only to pickman's log, since it may show the API token.

**Retry behaviour**

Each MR gets up to ``--fix-retries`` attempts (default: 3). If the limit is
reached, pickman posts a comment on the MR indicating that manual intervention
is required. Set ``--fix-retries 0`` to disable automatic pipeline fixing.

Each attempt is tracked per pipeline ID, so a new pipeline triggered by a rebase
or comment fix is treated independently. A pipeline whose failures all happen
in other MRs too does not count as an attempt, nor does one whose branch
cannot be rebased.

**Options**

- ``-F, --fix-retries``: Maximum pipeline-fix attempts per MR (default: 3, 0 to
  disable). Available on both ``step`` and ``poll`` commands.

CI Pipelines
------------

Pickman manages CI pipelines to avoid unnecessary runs.

**How it works**

A push with ``-o ci.skip`` starts no pipeline at all, not even a merge-request
pipeline for an open MR. Pickman uses this when pushing the branch for a new
MR, since creating the MR starts its pipeline. When pushing a pipeline fix or
changes for review comments it leaves out ``ci.skip``, so that the MR's
pipeline runs, unless no pipeline is needed, as below.

A push with ``ci.skip`` to an open MR still leaves a skipped pipeline, which
becomes the MR's head pipeline. Since it runs nothing, pickman looks past it to
the newest pipeline which did run, so that a failure from before the push is
still fixed, and a rebase waiting for that fix does not wait for ever.

Once a new MR is created, pickman checks that it has a pipeline with jobs,
and triggers one only if every MR pipeline for its head commit is skipped and
empty. GitLab can process the branch push after the MR exists, which puts a
skipped pipeline on top of the one which runs, so looking only at the newest
would start a second full pipeline, sharing the lab's boards with the first.

When pickman pushes a new version of an MR and runs its pipeline, any pipeline
for the MR which has yet to finish is testing code which is now gone, while
slowing the new one, so pickman cancels it once the push is done. This happens
for example when a pipeline fix is pushed and a review comment arrives while
its pipeline runs.

**Pipelines which are not needed**

A full pipeline runs about 140 jobs and takes one to two hours. When a review
only changes files which no job reads (for now just ``.pickman-history``), or
changes nothing at all, running the jobs again would just retry them. So pickman
pushes with ``ci.skip`` and says on the MR that no pipeline is needed, listing
any jobs which are still failing. A failure stays failed until something
changes it. Jobs which are manual, or skipped because they need a manual job,
do not run in a full pipeline either, so they do not count as failing.

Pickman used to start a pipeline with only the jobs which did not pass, using
the ``ONLY_JOBS`` pipeline variable (see ``.gitlab-ci.yml``). Such a pipeline is
a branch pipeline, so GitLab does not show it as the MR's pipeline. Pickman
treats one which it has recorded as the MR's pipeline while it is the newest for
the MR's commit, and when it passes, pickman says so on the MR, naming the
pipeline whose results it carries over for the other jobs. Pickman never merges
an MR itself.

**Summary**

===============================  ================  ==============================
Action                           Pipeline Skipped  Reason
===============================  ================  ==============================
Initial branch push for new MR   Yes               MR creation triggers pipeline
Push after rebase                Sometimes         Not once the pipeline is good
Push of a pipeline fix           No                MR pipeline runs
Push after review                Sometimes         Not if no job is affected
===============================  ================  ==============================

Usage
-----

To add a source branch to track::

    ./tools/pickman/pickman add-source us/next

This finds the merge-base commit between the master branch (ci/master) and the
source branch, and stores it in the database as the starting point for
cherry-picking.

To list all tracked source branches::

    ./tools/pickman/pickman list-sources

To compare branches and show commits that need to be cherry-picked::

    ./tools/pickman/pickman compare

This shows:

- The number of commits in the source branch (us/next) that are not in the
  master branch (ci/master)
- The last common commit between the two branches

To check current branch for problematic cherry-picks::

    ./tools/pickman/pickman check

This analyzes commits on the current branch and identifies cherry-picks with
large deltas compared to their original commits. By default, it:

- Shows only problematic commits (above 20% delta threshold)
- Ignores small commits (less than 10 lines changed)
- Skips merge commits (which have different delta characteristics)
- Uses color coding: red for ≥80% delta, yellow for ≥50% delta

Options:

- ``-t, --threshold``: Delta threshold as fraction (default: 0.2 = 20%)
- ``-m, --min-lines``: Minimum lines changed to check (default: 10)
- ``-v, --verbose``: Show detailed analysis for all commits
- ``--diff``: Show patch differences for problem commits
- ``--no-colour``: Disable color output in patch differences

Example output::

    Cherry-pick Delta% Original   Subject
    ----------- ------ ---------- -------
    aaea489b2a    100 9bab7d2a7c net: wget: let wget_with_dns work with dns disabled
    e557daec17     89 f0315babfb hash: Plumb crc8 into the hash functions
    
    2 problem commit(s) found

This helps identify cherry-picks that may have been applied incorrectly or
need manual review due to significant differences from the original commits.

To check GitLab permissions for the configured token::

    ./tools/pickman/pickman check-gitlab

This verifies that the GitLab token has the required permissions to push
branches and create merge requests. Use ``-r`` to specify a different remote.
Similarly, ``check-external`` checks that pickman can open pull requests in
the projects listed in the config file (see `Tools Maintained Elsewhere`_).

To show the next set of commits to cherry-pick from a source branch::

    ./tools/pickman/pickman next-set us/next

This finds commits between the last cherry-picked commit and the next merge
commit in the source branch. It stops at the merge commit since that typically
represents a logical grouping of commits (e.g., a pull request).

To count the total remaining merges to process::

    ./tools/pickman/pickman count-merges us/next

This shows how many merge commits remain on the first-parent chain between the
last cherry-picked commit and the source branch tip.

To list the commits which pickman skipped over without ever considering them::

    ./tools/pickman/pickman missed us/main

This lists each commit between pickman's starting point and the current source
position which has no row in the database. The starting point is the first
commit on the first-parent chain to contain the oldest commit in the database,
so older history is left out. A row from any source counts, since one source
may take over from another (see ``switch-source``). The commits are split into
those with no commit of the same subject on ``ci/master`` and those which
arrived there some other way. The subject is only a guide: a commit may have
been reworded, or folded into another one.

To show the next N merges that will be applied::

    ./tools/pickman/pickman next-merges us/next

This shows the upcoming merge commits on the first-parent chain, useful for
seeing what's coming up. Use ``-c`` to specify the count (default 10).

To apply the next set of commits using a Claude agent::

    ./tools/pickman/pickman apply us/next

This uses the Claude Agent SDK to automate the cherry-pick process. The agent
will:

- Run git status to check the repository state
- Cherry-pick each commit in order
- Handle simple conflicts automatically
- Report status after completion

To push the branch and create a GitLab merge request::

    ./tools/pickman/pickman apply us/next -p

Options for the apply command:

- ``-b, --branch``: Branch name to create (default: cherry-<hash>)
- ``-p, --push``: Push branch and create GitLab MR
- ``-r, --remote``: Git remote for push (default: ci)
- ``-t, --target``: Target branch for MR (default: master)

On successful cherry-pick, an entry is appended to ``.pickman-history`` with:

- Date and source branch
- Branch name and list of commits
- The agent's conversation log

This file is committed automatically and included in the MR description when
using ``-p``. The entry is committed on the cherry-pick branch, which pickman
checks out first in case the agent leaves HEAD elsewhere. If it cannot check
the branch out cleanly, it stops with an error rather than commit the entry
anywhere else.

The commits only count as applied once they are in a merge request, so that
a set which never gets that far is not lost for good. Each is then linked to
the merge request in the database, so that it can be found if the merge
request is closed without merging. Without ``-p`` the commits stay 'pending'
and the source does not move on; once the branch is in a merge request, use
``commit-source`` to move on.

The agent may stop part-way through a set, e.g. on a conflict it cannot
resolve, yet still report success. So before pushing, pickman looks on the
branch for the '(cherry picked from commit <hash>)' line of each commit. Any
which is not there is parked as a conflict (see `Parked Conflicts`_) rather
than recorded as applied, and the merge request lists it under 'Not picked'.
A commit needs no such line if the agent may skip it as already applied, if it
is a savedefconfig resync, which qconfig.py makes again, or if it only changes
tools maintained as separate projects. If none of the commits is on the
branch, nothing is pushed.

If GitLab cannot create the merge request once the branch is pushed, pickman
tries twice more, 30 seconds apart. If the push or the merge request still
fails, the commits are recorded as 'unpushed' and the source moves on, since
running the agent again each time would not help. The failure is logged as an
error, every ``step`` and ``poll`` round says how many commits are unpushed,
and they are listed with the parked conflicts (see `Parked Conflicts`_), for
``parked --retry --push`` to try again.

Ad-hoc Cherry-picking
~~~~~~~~~~~~~~~~~~~~~

To cherry-pick commits without using a registered source branch::

    ./tools/pickman/pickman pick <commit-spec>

The ``pick`` command supports three input formats:

1. **Commit range**: Cherry-pick all commits in a range::

       ./tools/pickman/pickman pick abc123..def456

2. **Merge commit**: Cherry-pick all commits that were part of a merge::

       ./tools/pickman/pickman pick <merge-hash>

   This extracts all commits from the merged branch (excluding the merge
   commit itself) and cherry-picks them.

3. **Single commit**: Cherry-pick a single non-merge commit::

       ./tools/pickman/pickman pick <commit-hash>

Like ``apply``, this uses a Claude agent to handle the cherry-picks and resolve
simple conflicts. However, unlike ``apply``:

- No source branch registration is required
- Commits are not tracked in the database
- No automatic position updates after completion

This is useful for one-off cherry-picks or when you need to quickly grab
specific commits without setting up full tracking.

To push the branch and create a GitLab merge request::

    ./tools/pickman/pickman pick abc123..def456 -p

Options for the pick command:

- ``-b, --branch``: Branch name to create (default: pick-<hash>)
- ``-p, --push``: Push branch and create GitLab MR
- ``-r, --remote``: Git remote for push (default: ci)
- ``-t, --target``: Target branch for MR (default: master)

After successfully applying commits, update the database to record progress::

    ./tools/pickman/pickman commit-source us/next <commit-hash>

This updates the last cherry-picked commit for the source branch, so subsequent
``next-set`` and ``apply`` commands will start from the new position.

To pivot to a renamed or post-release upstream branch (for example, when
``us/next`` is exhausted and integration moves to ``us/master``)::

    ./tools/pickman/pickman switch-source us/next us/master

This seeds a new ``us/master`` source entry with the last commit cherry-picked
from ``us/next``, so subsequent ``next-set``/``apply``/``step`` commands resume
from the same point on the new branch. Pickman verifies the seed commit is
reachable from the new source so it does not re-apply already-picked commits.
The old source entry is kept in the database for reference; remove it manually
if no longer needed.

Options for the switch-source command:

- ``--at <commit>``: Override the start commit (default: inherit from the old
  source's last cherry-picked commit)
- ``-f, --force``: Overwrite an existing entry for the new source

To check open MRs for comments and address them::

    ./tools/pickman/pickman review

This lists open pickman MRs (those with ``[pickman]`` in the title), checks each
for unresolved comments, and uses a Claude agent to address them. Comments which
pickman posts itself, such as a note about a pipeline it starts, are not review
comments, so they are ignored. The agent will:

- Make code changes based on the feedback
- Create a local branch with version suffix (e.g., ``cherry-abc123-v2``)
- Use ``--keep-empty`` when rebasing to preserve empty merge commits

The agent also rebases an MR which has merge conflicts, even if there are no
comments. If the only conflict is in ``.pickman-history``, as happens when
another pickman MR is merged, since GitLab cannot tell that both sides only
add entries, pickman rebases the MR itself, keeping the entries from both, and
says so on the MR. It waits for any running pipeline to finish first, so that
the pipeline's results are not lost.

An MR which is only behind its target is rebased once its pipeline passes, so
that it is ready to merge. Since the series is the same and is known to pass,
the rebased branch is pushed without running the pipeline again, as is one
rebased for a conflict in ``.pickman-history`` after its pipeline passes.
Otherwise each rebase would need a full pipeline, using a lot of CI time each
time the target moves. Until its pipeline passes, such an MR is rebased only
while the agent is addressing comments.

Pushing to an MR's branch resets its approvals, so an approved MR which is only
behind is left alone: GitLab's own rebase, used when the MR is merged, keeps
them. A conflict in ``.pickman-history`` still needs pickman's rebase, so the
note on the MR then says that it needs approving again.

A pipeline which fails only in jobs which the pipeline fix leaves alone, since
they also fail in other MRs or the lab board was not usable, counts as
passing here, since the series is not to blame. pickman waits for the pipeline
fix to look at a failed pipeline before rebasing, so that it knows which kind
of failure it is.

When the agent rebases an MR to resolve a real conflict, with no comments to
address, the branch is likewise pushed without running a passing pipeline
again. Resolving a conflict can change a commit, though, so pickman compares
each commit's patch ID (leaving out ``.pickman-history``) before and after
the rebase and lists any which change on the MR. A pipeline can then be
started by hand if they need testing before merging. Changes made for review
comments always run the pipeline.

After processing, pickman:

- Marks comments as processed in the database (to avoid reprocessing)
- Updates the MR description with the agent's conversation log
- Appends the review handling to ``.pickman-history``
- Force pushes the result to the original remote branch to update the existing
  MR, and runs CI on it (see `CI Pipelines`_)

Options for the review command:

- ``-r, --remote``: Git remote (default: ci)

To automatically create an MR if none is pending::

    ./tools/pickman/pickman step us/next

This command performs the following:

1. Checks for merged pickman MRs and updates the database with the last
   cherry-picked commit from each merged MR
2. Checks for open pickman MRs (those with ``[pickman]`` in the title)
3. If open MRs exist, processes any review comments using Claude agent
4. If open MRs are below ``--max-mrs`` limit, runs ``apply`` with ``--push``
   to create a new one

This is useful for automated workflows. The ``--max-mrs`` option controls how
many MRs can be open simultaneously (default: 5), allowing parallel review of
multiple cherry-pick sets. The automatic database update on merge means you
don't need to manually run ``commit-source`` after each MR is merged, and
review comments are handled automatically.

Options for the step command:

- ``-F, --fix-retries``: Max pipeline-fix attempts per MR (default: 3, 0 to disable)
- ``-m, --max-mrs``: Maximum open MRs allowed (default: 5)
- ``-r, --remote``: Git remote for push (default: ci)
- ``-t, --target``: Target branch for MR (default: master)

To run step continuously in a polling loop::

    ./tools/pickman/pickman poll us/next

This runs the ``step`` command repeatedly with a configurable interval,
creating new MRs as previous ones are merged. Press Ctrl+C to stop.

Ctrl+C can land part way through a round, for example while an agent is running
or a branch is being pushed. To stop between rounds instead, run this in the
same directory as the poll::

    ./tools/pickman/pickman stop

To pick up a change to pickman's code, ask the poll to restart::

    ./tools/pickman/pickman restart

Each leaves a request in ``.pickman.request``, which the poll checks at the end
of each round and every few seconds while it sleeps. On ``stop`` it exits. On
``restart`` it runs itself again with the same arguments, so it stays in the
same terminal. A SIGTERM also stops the poll once its round is done. A request
left from before the poll starts is dropped.

If a command fails part way through a round, for example a ``git fetch`` which
cannot reach the server, the poll prints the command and its error output, then
sleeps and tries again in the next round. It only carries on if the tree is
still on a branch with nothing in progress: if the failure leaves a rebase,
cherry-pick, merge or revert unfinished, or HEAD detached, the poll stops so
that someone can look. Any other exception also stops the poll, with its
traceback, since that points to a bug in pickman.

Each request to GitLab gives up after two minutes, so a server which stops
answering part way through a reply cannot hold up the poll. The round fails,
as it does when GitLab cannot be reached at all, and the poll tries again in
the next round.

Upstream opens its next branch at -rc2. From then until the release, its main
branch only takes fixes, which it also merges into next with each release
candidate. Then it merges next into main at the release. To follow this, give
the next branch with ``-n``::

    ./tools/pickman/pickman poll us/main -n us/next

While on main, the poll picks nothing past the -rc2 tag. Once next has -rc2, it
switches to next, starting from the position on main, as ``switch-source``
does. Commits already picked from main, even those past -rc2, are skipped when
they reach next. Once main has all of next, i.e. after the release, it switches
back to main, starting from the position on next. Each switch is logged and the
database keeps the branch which the poll is on, so a restart carries on with
that branch. Commits parked on one branch stay with it, so use ``parked`` with
that branch to retry them.

Options for the poll command:

- ``-F, --fix-retries``: Max pipeline-fix attempts per MR (default: 3, 0 to disable)
- ``-i, --interval``: Interval between steps in seconds (default: 300)
- ``-m, --max-mrs``: Maximum open MRs allowed (default: 5)
- ``-n, --next``: Branch for the next release, e.g. ``us/next``, to pick from
  between -rc2 and the release
- ``-r, --remote``: Git remote for push (default: ci)
- ``-t, --target``: Target branch for MR (default: master)

To push a branch using the GitLab API token for authentication::

    ./tools/pickman/pickman push-branch <branch-name>

This is useful when you want commits to appear as coming from the token owner
(e.g., a pickman bot account) rather than the user's configured git credentials.

It pushes ``HEAD``, since an agent may leave its work on a local branch named
after the MR's, such as ``cherry-abc123-v2``. So that a checkout left on another
branch, or part way through a rebase, does not send the wrong commits to an MR,
pickman refuses to push unless ``HEAD`` is on the branch or one named after it.
This applies to every push pickman makes.

Options for the push-branch command:

- ``-r, --remote``: Git remote (default: ci)
- ``-f, --force``: Force push (overwrite remote branch)

Checking Status
~~~~~~~~~~~~~~~

To see, at a glance, how far behind upstream the downstream branch is and how
much drift it carries::

    ./tools/pickman/pickman status us/master

This reports three things: the upstream series (first-parent merges) not yet
cherry-picked; the commits parked as conflicts; and the drift which should be
resynced to upstream, including what fraction of the divergence from upstream
that drift represents.  It reads the refs as they are, so fetch first for an
up-to-date picture.  The drift count is the accurate, slower one by default
(see below); pass ``-s`` for a quick estimate, or ``-b`` to name a different
downstream branch.

A parked conflict is a commit which pickman tried to cherry-pick, hit a
conflict on and moved past.  Its change is then missing from the downstream
branch until something else applies it - with no merge request and no CI
failure - so a later commit which merely adjusts that change can land without
it, leaving the branch subtly wrong.  Because this is easy to miss, the parked
backlog is also printed at the end of every ``step`` and ``poll`` run.

By default the comparison uses the tracked source position as the upstream
side, or where the source meets another tracked source's position, if that is
further on.  Upstream merges next into main at each release, so pickman brings
next's commits in through main while the position of next stays where it is;
measured from there, next would look thousands of commits behind.  Status says
which source the position is reached through, and gives the source's own
position too.  The same position is used by ``drift``.

``--upstream COMMIT`` overrides the position, read-only, so drift becomes a
function of the (branch, upstream) pair and can be evaluated for a past point
by pairing it with a rewound ``-b``::

    ./tools/pickman/pickman status us/master \
        -b $(git rev-list -1 --before=2026-04-27 ci/master) \
        --upstream <position on 2026-04-27> -s

The upstream position for a past date is not derivable from cherry-pick
trailers alone - picks are not a clean prefix of upstream, so the trailers do
not pin the frontier - so supply the historical position from wherever it is
reconstructed (e.g. the ``cherry-<hash>`` merge history).

Parked Conflicts
~~~~~~~~~~~~~~~~

To list the commits which were tried, hit a conflict and moved past::

    ./tools/pickman/pickman parked us/main

The exit code is 1 while anything is parked, so this can be used as a check.
Each parked commit is a change which is simply missing from the downstream
branch, with no merge request and no CI failure to show for it. Commits which
were picked but never reached a merge request ('unpushed') are listed too,
since they are just as missing.

A conflict is often only true of the tree as it stood at the time.  Once the
change it clashed with has itself been picked, the commit applies cleanly, so
it is worth trying again::

    ./tools/pickman/pickman parked us/main --retry

This tries each parked commit against the current branch and puts the ones
which now apply on a branch of their own, ready to push with ``-p``.  They are
only recorded as applied once that branch is in a merge request, so without
``-p`` they stay parked.  Those which still conflict stay parked.  Merges are
left alone, since a merge carries no change of its own.  Use ``-n`` to see what
would apply without keeping anything.

The retry is a plain cherry-pick, with no agent, so it does not redo the work
the agent did on a conflict.  An unpushed commit which needed that work
conflicts again, and is then parked as a conflict, which says what it is.
When the target has a split config (see `Split Config`_), each commit which
applies is adapted as ``split-check -f`` would do, with the note it prints added
to the commit message, and anything left over goes in the MR description.

To have the retry take commits which pickman wrongly recorded as applied,
e.g. ones which never reached a merge request, set them to 'unpushed' by hand
first, with the poll stopped and a backup of the database::

    sqlite3 .pickman.db "UPDATE pcommit SET status = 'unpushed' \
        WHERE status = 'applied' AND chash LIKE 'b092bf67377e%'"

When a set of commits is applied, pickman checks whether any of them touch a
file which a parked commit also touches, and says so on the console and in the
merge request.  A parked commit's change is missing from the tree, so a later
commit which adjusts that same file may be adjusting work which is not there -
the tree still builds and CI stays green, but a board can misbehave for
months.  The overlap is reported rather than refused, since with a large
backlog it would otherwise be impossible to make progress; the decision is
left to review, where it belongs.

Two quite different things show up as a difference from upstream.  A hunk may
have been mangled on the way in, in a file both trees have: that is small, safe
and reviewable at a glance.  Or a file upstream has may never have arrived at
all, in which case putting it back adds the whole thing - a feature, not a
tidy-up, which needs a build and often a matching Makefile or Kconfig entry to
be of any use.

These are reported apart, and ``drift-fix`` reverts only the mangled hunks by
default.  Use ``drift-fix --missing`` to restore the absent files, which is
committed with a message describing what it really is; where the commit which
adds such a file is itself parked as a conflict, that is named too, since it
explains the change far better than guessing at a conflict resolution.

Each area is checked before it is committed, by default with
``um build sandbox``; a non-zero exit drops that area rather than offering it.
The command is whatever ``--build-cmd`` or the ``[build]`` section of
``~/.config/pickman.conf`` says.  It runs through a shell and only its exit
status is looked at, so it may chain and run tests as well as build::

    [build]
    command = um build sandbox && um test dm

It is run once against the tree as it stands before any area is touched.  A
command which cannot pass a clean tree says nothing useful about a reverted
one, and would otherwise decline every area - which reads as caution rather
than as a broken command.  That is worth doing: a revert can compile
perfectly and still be wrong, since a downstream test may depend on the very
bytes being reverted - one test reads the first 32 bytes of the README and
asserts them, so restoring a single leading space there builds fine and fails
two tests.  A check which passes says the check passed, nothing more.

Sandbox compiles very little driver or arch code, so a revert can pass that
check and still break the board it was written for.  Pickman therefore also
builds a few boards which do compile the reverted lines, with buildman from
the tree being fixed.  It asks ``codman boards`` which boards build the lines
each drift hunk touches: codman works this out from the Makefiles, qconfig's
database and unifdef, without building anything, so a hunk inside an
``#ifdef`` is checked on a board which has that option on.  Up to
``--max-boards`` boards are chosen (default 4, 0 to skip) to cover as many
files as possible, preferring ARM, RISC-V and x86 boards since their
toolchains are the common ones.  A board which fails is built again without
the revert, so that one which is already broken, or has no toolchain
installed, is not held against it.  When the errors name some of the
reverted files, the area is tried again without them.

Drift is not always a mangled conflict resolution.  Sometimes an upstream
commit never arrived at all, and the part of it in a file which otherwise
arrived shows up as drift.  Reverting just that part can bring in code which
uses a struct member or function from the rest of the commit.  So pickman
blames upstream for the lines each revert puts back (and searches upstream
for the commit which removed any lines it takes away), and where that commit
never reached the downstream branch and its change to some other file is
missing too, it declines the file and prints the commit to pick instead::

    drivers/clk: declining 1 file(s) which would apply only part of an
    upstream commit which never arrived:
      drivers/clk/imx/clk-composite-8m.c: part of eeb2db1edcc clk: imx: ...
        its change to 2 other file(s) is missing too, e.g. ...
        run: pickman pick eeb2db1edcc

A commit which the revert does bring in whole is named in the commit
message instead, so a reviewer can see which upstream fixes are arriving.

When upstream renames a directory, the pick of that rename carries any
downstream work on its files to the new paths, but the downstream commits
only ever named the old ones, and blame credits the lines to the pick.  That
work would then look like drift.  So renames since the trees diverged are
followed: a file a downstream commit touched under its old path counts as
touched under its new one, and a hunk whose lines such a commit added is
wanted rather than drift.

A revert can also build perfectly and still lose something.  Where this tree
has replaced a hook upstream calls from common code - with an event, say -
reverting a board to upstream's version brings back a definition of the
hook which nothing here calls, so whatever it did silently stops.  So a file
whose revert would define a global function which upstream calls from another
file, but nothing here calls, is declined::

    board/nxp: declining 1 file(s) whose revert would add a function nothing
    here calls:
      board/nxp/lx2160a/lx2160a.c: board_fix_fdt(), which upstream calls from
      common/board_f.c

Some deltas are correct downstream work which provenance cannot explain,
because no commit accounts for them.  Those belong in ``.pickman-diverge``
with a reason saying why, so that nobody reverts them again later.

``drift-fix --missing`` declines a file whose commit left other files absent
too, since restoring one file of a commit applies only half a change - the
Makefile entry which builds it, or the devicetree which includes it, may still
be missing.  It prints the commit to cherry-pick instead.  Where the commit is
one pickman parked as a conflict that is a record, shown as ``recorded``;
otherwise it is found by searching the log, shown as ``inferred``, which is a
good starting point rather than a fact.

On a tree with a split config (see `Split Config`_), pickman converts each
commit it picks, e.g. ``CONFIG_IS_ENABLED(FOO)`` becomes
``IS_ENABLED(CONFIG_FOO)`` and ``CONFIG_TEXT_BASE`` becomes
``CONFIG_PPL_TEXT_BASE``. A hunk which differs from upstream only in that way
says the same thing, so the report counts it on a line of its own and
``drift-fix`` leaves it alone. To decide, pickman converts the upstream side
with the same code which ``split-check`` uses and compares the two sides,
ignoring the order of the lines, since a savedefconfig may move a renamed
option. A hunk which also changes something else is still drift.

Files inside a vendored subtree - ``dts/upstream``, mbedtls, lwip - are left
out of all of this.  They track a different project and are carried by
``update-subtree.sh``, so reverting a delta there would be undone by the next
pull, much as reverting a defconfig reorder is undone by the next
savedefconfig.  They are counted and reported separately rather than ignored:
those deltas are deliberate local changes which have to survive every subtree
update, so the count is the maintenance cost of carrying the subtree and is
worth watching even though pickman cannot act on it.

Provenance alone cannot make this distinction.  A subtree squash commit
carries no cherry-pick line, so it reads as downstream-original and everything
under it as wanted - which would make the same file look wanted or drifted
depending only on how recently the subtree was pulled.  The paths are
therefore tested for by name.

Checking Drift from Upstream
~~~~~~~~~~~~~~~~~~~~~~~~~~~~

To report deltas from upstream which no downstream commit accounts for::

    ./tools/pickman/pickman drift us/master

Options:

- ``-l`` list each file which has drift, worst first
- ``-d`` show the drift as a patch
- ``-s`` skip blaming the files which downstream commits have touched; faster
  but misses drift inside them
- ``-f`` list each drift hunk with the fingerprint ``drift-accept -u`` takes
- ``-o`` list the commits picked from a series no tracked source has
- ``-b`` downstream branch to examine (default: ci/master)
- ``--upstream COMMIT`` compare against this upstream commit rather than the
  tracked source position (read-only), e.g. to back-fill historical drift

By default pickman blames those touched files, which finds drift inside them
but takes a few minutes on a large tree.  A shallow run says how many files it
took on trust rather than looking inside, since drift hidden in a file with
real downstream changes is easy to miss and is often the most interesting.
The exit code is 1 if there is any drift, so this can be used as a check.

The report also separates out the drift in files no downstream commit has ever
touched.  That drift cannot have a justification, so it is the safest thing to
revert; ``drift-fix -u`` does only those.

A commit which records '(cherry picked from commit X)' has only really come
from upstream if a tracked source has X.  A pick from a series which upstream
never took is counted as downstream work instead, since upstream has no such
change to match; ``-o`` lists those, which is worth a look as upstream moves
and takes some of the series.

To record a delta as intentional, exempting it from the above::

    ./tools/pickman/pickman drift-accept .gitlab-ci.yml -m 'Downstream CI'
    ./tools/pickman/pickman drift-accept 'test/hooks/' -m 'Downstream hooks'
    ./tools/pickman/pickman drift-accept lib/efi.c -u a3f19c2b8d41 -m 'Ours'

This writes ``.pickman-diverge``, which should be committed. Without ``-u`` the
whole file is accepted; with it, only the hunk with that fingerprint, which
``drift -f`` prints.

To record many paths with one reason, read them from a file (or from stdin
with ``-``), and use ``-n`` to see what would happen without writing::

    ./tools/pickman/pickman drift-accept --from reorder-only.txt \
        -m 'Ordering follows downstream Kconfig'

To revert drift back to upstream::

    ./tools/pickman/pickman drift-fix us/master

Options:

- ``-c`` number of areas of the tree to fix at once (default: 1)
- ``--paths GLOB...`` only fix files matching these globs
- ``-u`` only fix files which no downstream commit has ever touched, whose
  drift therefore cannot be wanted; the safest first run
- ``-p`` push each branch and open an MR for it
- ``-s`` skip blaming touched files, matching a shallow ``drift`` run
- ``--max-boards N`` most boards to build, beyond the build command, which
  compile the reverted files (default 4, 0 to skip)
- ``-r`` git remote for the push (default: ci)
- ``-t`` target branch for the MR (default: master)

Each area gets its own branch and MR, so run it again to work through the rest.

See `Drift from Upstream`_ for what counts as drift and why.

Requirements
------------

To use the ``apply`` command, install the Claude Agent SDK::

    pip install claude-agent-sdk

You will also need an Anthropic API key set in the ``ANTHROPIC_API_KEY``
environment variable.

To use the ``-p`` (push) option for GitLab integration, install python-gitlab::

    pip install python-gitlab

You will also need a GitLab API token. The token can be configured in a config
file or environment variable. Pickman checks in this order:

1. Config file ``~/.config/pickman.conf``::

       [gitlab]
       token = glpat-xxxxxxxxxxxxxxxxxxxx

2. ``GITLAB_TOKEN`` environment variable
3. ``GITLAB_API_TOKEN`` environment variable

See `GitLab Personal Access Tokens`_ for instructions on creating a token.
The token needs ``api`` and ``write_repository`` scopes. Using a dedicated bot
account for pickman is recommended - this ensures all commits pushed by pickman
appear as coming from the bot account rather than individual users.

.. _GitLab Personal Access Tokens:
   https://docs.gitlab.com/ee/user/profile/personal_access_tokens.html

To send changes to tools which are maintained elsewhere (see
`Tools Maintained Elsewhere`_), install the GitHub CLI (``gh``) and log in with
``gh auth login``, using an account which can push to each project. Run
``check-external`` to make sure everything is in place.

Database
--------

Pickman uses a sqlite3 database (``.pickman.db``) to track state. The schema
version is stored in the ``schema_version`` table and migrations are applied
automatically when the database is opened.

Tables
~~~~~~

**source**
    Tracks source branches and their cherry-pick progress.

    - ``id``: Primary key
    - ``name``: Branch name (e.g., 'us/next')
    - ``last_commit``: Hash of the last commit cherry-picked from this branch

**pcommit**
    Tracks individual commits being cherry-picked.

    - ``id``: Primary key
    - ``chash``: Original commit hash
    - ``source_id``: Foreign key to source table
    - ``mergereq_id``: Foreign key to mergereq table (optional)
    - ``subject``: Commit subject line
    - ``author``: Commit author
    - ``status``: One of 'pending', 'applied' (in a merge request),
      'skipped', 'conflict' or 'unpushed' (picked, but the push or the merge
      request failed)
    - ``cherry_hash``: Hash of the cherry-picked commit (if applied)

**mergereq**
    Tracks merge requests created for cherry-picked commits.

    - ``id``: Primary key
    - ``source_id``: Foreign key to source table
    - ``branch_name``: Git branch name for this MR
    - ``mr_id``: GitLab merge request ID
    - ``status``: One of 'open', 'merged', 'closed'
    - ``url``: URL to the merge request
    - ``created_at``: Timestamp when the MR was created

**comment**
    Tracks MR comments that have been processed by the review agent.

    - ``id``: Primary key
    - ``mr_iid``: GitLab merge request IID
    - ``comment_id``: GitLab comment/note ID
    - ``processed_at``: Timestamp when the comment was processed

    This table prevents the same comment from being addressed multiple times
    when running ``review`` or ``poll`` commands.

**pipeline_fix**
    Tracks pipeline fix attempts per MR to avoid reprocessing.

    - ``id``: Primary key
    - ``mr_iid``: GitLab merge request IID
    - ``pipeline_id``: GitLab pipeline ID
    - ``attempt``: Attempt number
    - ``status``: Result ('success', 'failure', 'no_change', 'skipped',
      'no_jobs')
    - ``created_at``: Timestamp when the attempt was made

    The ``(mr_iid, pipeline_id)`` pair is unique, so each pipeline is only
    processed once.

Configuration
-------------

The branches to compare are configured as constants in control.py:

- ``BRANCH_MASTER``: The main branch to compare against (default: ci/master)
- ``BRANCH_SOURCE``: The source branch with commits to cherry-pick
  (default: us/next)

Testing
-------

To run the functional tests::

    ./tools/pickman/pickman test

Or using pytest::

    python3 -m pytest tools/pickman/ftest.py -v
