# SPDX-License-Identifier: GPL-2.0+
#
# Copyright 2025 Canonical Ltd.
# Written by Simon Glass <simon.glass@canonical.com>
#
# pylint: disable=too-many-lines
"""Tests for pickman."""

import asyncio
import argparse
import ast
import inspect
import json
import os
import shutil
import signal
import socket
import sqlite3
import subprocess
import sys
import tempfile
import unittest
from unittest import mock

import requests  # pylint: disable=import-error

# Allow 'from pickman import xxx' to work via symlink
our_path = os.path.dirname(os.path.realpath(__file__))
sys.path.insert(0, os.path.join(our_path, '..'))

# pylint: disable=wrong-import-position,import-error,cyclic-import
from u_boot_pylib import claude
from u_boot_pylib import command
from u_boot_pylib import terminal
from u_boot_pylib import tools
from u_boot_pylib import tout

from pickman import __main__ as pickman
from pickman import agent
from pickman import control
from pickman import database
from pickman import drift
from pickman import extern
from pickman import gitlab_api as gitlab
from pickman import splitcfg

# Keep the tests away from the user's config file, so that its settings (such
# as external projects) do not affect them. Tests which need a config file
# patch this. Only do it while the tests run: every pickman command imports
# this module, so patching on import would hide the config from them too
NO_CONFIG = mock.patch.object(gitlab, 'CONFIG_FILE',
                              '/nonexistent/pickman.conf')


def setUpModule():  # pylint: disable=invalid-name
    """Point the config file away from the user's own"""
    NO_CONFIG.start()


def tearDownModule():  # pylint: disable=invalid-name
    """Put back the config file"""
    NO_CONFIG.stop()

# Test URL constants
TEST_OAUTH_URL = 'https://oauth2:test-token@gitlab.com/group/project.git'

# Merge request made by a test, number 5
MR_URL = 'https://gitlab.com/group/project/-/merge_requests/5'
TEST_HTTPS_URL = 'https://gitlab.com/group/project.git'
TEST_SSH_URL = 'git@gitlab.com:group/project.git'
TEST_MR_URL = 'https://gitlab.com/group/project/-/merge_requests/42'
TEST_MR_42_URL = 'https://gitlab.com/mr/42'
TEST_MR_1_URL = 'https://gitlab.com/mr/1'
TEST_SHORT_OAUTH_URL = 'https://oauth2:token@gitlab.com/g/p.git'


class TestCommit(unittest.TestCase):
    """Tests for the Commit namedtuple."""

    def test_commit_fields(self):
        """Test Commit namedtuple has correct fields."""
        commit = control.Commit(
            'abc123def456',
            'abc123d',
            'Test commit subject',
            '2024-01-15 10:30:00 -0600'
        )
        self.assertEqual(commit.hash, 'abc123def456')
        self.assertEqual(commit.chash, 'abc123d')
        self.assertEqual(commit.subject, 'Test commit subject')
        self.assertEqual(commit.date, '2024-01-15 10:30:00 -0600')


class TestRunGit(unittest.TestCase):
    """Tests for run_git function."""

    def test_run_git(self):
        """Test run_git returns stripped output."""
        result = command.CommandResult(stdout='  output with spaces  \n')
        command.TEST_RESULT = result
        try:
            with terminal.capture():
                out = control.run_git(['status'])
            self.assertEqual(out, 'output with spaces')
        finally:
            command.TEST_RESULT = None


class TestCompareBranches(unittest.TestCase):
    """Tests for compare_branches function."""

    def test_compare_branches(self):
        """Test compare_branches returns correct count and commit."""
        results = iter([
            '42',  # rev-list --count
            'abc123def456789',  # merge-base
            'abc123def456789\nabc123d\nTest subject\n2024-01-15 10:30:00 -0600',
        ])

        def handle_command(**_):
            return command.CommandResult(stdout=next(results))

        command.TEST_RESULT = handle_command
        try:
            with terminal.capture():
                count, commit = control.compare_branches('master', 'source')

            self.assertEqual(count, 42)
            self.assertEqual(commit.hash, 'abc123def456789')
            self.assertEqual(commit.chash, 'abc123d')
            self.assertEqual(commit.subject, 'Test subject')
            self.assertEqual(commit.date, '2024-01-15 10:30:00 -0600')
        finally:
            command.TEST_RESULT = None

    def test_compare_branches_zero_commits(self):
        """Test compare_branches with zero commit difference."""
        results = iter([
            '0',
            'def456abc789',
            'def456abc789\ndef456a\nMerge commit\n2024-02-20 14:00:00 -0500',
        ])

        def handle_command(**_):
            return command.CommandResult(stdout=next(results))

        command.TEST_RESULT = handle_command
        try:
            with terminal.capture():
                count, commit = control.compare_branches('branch1', 'branch2')

            self.assertEqual(count, 0)
            self.assertEqual(commit.chash, 'def456a')
        finally:
            command.TEST_RESULT = None


class TestParseArgs(unittest.TestCase):
    """Tests for parse_args function."""

    def test_parse_add_source(self):
        """Test parsing add-source command."""
        args = pickman.parse_args(['add-source', 'us/next'])
        self.assertEqual(args.cmd, 'add-source')
        self.assertEqual(args.source, 'us/next')

    def test_parse_apply(self):
        """Test parsing apply command."""
        args = pickman.parse_args(['apply', 'us/next'])
        self.assertEqual(args.cmd, 'apply')
        self.assertEqual(args.source, 'us/next')
        self.assertIsNone(args.branch)

    def test_parse_apply_with_branch(self):
        """Test parsing apply command with branch."""
        args = pickman.parse_args(['apply', 'us/next', '-b', 'my-branch'])
        self.assertEqual(args.cmd, 'apply')
        self.assertEqual(args.source, 'us/next')
        self.assertEqual(args.branch, 'my-branch')

    def test_parse_commit_source(self):
        """Test parsing commit-source command."""
        args = pickman.parse_args(['commit-source', 'us/next', 'abc123'])
        self.assertEqual(args.cmd, 'commit-source')
        self.assertEqual(args.source, 'us/next')
        self.assertEqual(args.commit, 'abc123')

    def test_parse_switch_source(self):
        """Test parsing switch-source command."""
        args = pickman.parse_args(['switch-source', 'us/next', 'us/master'])
        self.assertEqual(args.cmd, 'switch-source')
        self.assertEqual(args.old_source, 'us/next')
        self.assertEqual(args.new_source, 'us/master')
        self.assertIsNone(args.at)
        self.assertFalse(args.force)

    def test_parse_switch_source_options(self):
        """Test parsing switch-source with --at and --force."""
        args = pickman.parse_args(['switch-source', 'us/next', 'us/master',
                                   '--at', 'abc123', '-f'])
        self.assertEqual(args.at, 'abc123')
        self.assertTrue(args.force)

    def test_parse_compare(self):
        """Test parsing compare command."""
        args = pickman.parse_args(['compare'])
        self.assertEqual(args.cmd, 'compare')

    def test_parse_test(self):
        """Test parsing test command."""
        args = pickman.parse_args(['test'])
        self.assertEqual(args.cmd, 'test')

    def test_parse_no_command(self):
        """Test parsing with no command raises error."""
        with terminal.capture():
            with self.assertRaises(SystemExit):
                pickman.parse_args([])


class TestMain(unittest.TestCase):
    """Tests for main function."""

    def test_add_source(self):
        """Test add-source command"""
        results = iter([
            'abc123def456',  # merge-base
            'abc123d\nTest subject',  # log
        ])

        def handle_command(**_):
            return command.CommandResult(stdout=next(results))

        # Use a temp database file
        fd, db_path = tempfile.mkstemp(suffix='.db')
        os.close(fd)
        os.unlink(db_path)
        old_db_fname = control.DB_FNAME
        control.DB_FNAME = db_path
        database.Database.instances.clear()

        command.TEST_RESULT = handle_command
        try:
            args = argparse.Namespace(cmd='add-source', source='us/next')
            with terminal.capture() as (stdout, _):
                ret = control.do_pickman(args)
            self.assertEqual(ret, 0)
            output = stdout.getvalue()
            self.assertIn("Added source 'us/next' with base commit:", output)
            self.assertIn('Hash:    abc123d', output)
            self.assertIn('Subject: Test subject', output)

            # Verify database was updated
            database.Database.instances.clear()
            dbs = database.Database(db_path)
            dbs.start()
            self.assertEqual(dbs.source_get('us/next'), 'abc123def456')
            dbs.close()
        finally:
            command.TEST_RESULT = None
            control.DB_FNAME = old_db_fname
            if os.path.exists(db_path):
                os.unlink(db_path)
            database.Database.instances.clear()

    def test_main_compare(self):
        """Test main with compare command."""
        results = iter([
            '10',
            'abc123',
            'abc123\nabc\nSubject\n2024-01-01 00:00:00 -0000',
        ])

        def handle_command(**_):
            return command.CommandResult(stdout=next(results))

        # Use a temp database file
        fd, db_path = tempfile.mkstemp(suffix='.db')
        os.close(fd)
        os.unlink(db_path)
        old_db_fname = control.DB_FNAME
        control.DB_FNAME = db_path
        database.Database.instances.clear()

        command.TEST_RESULT = handle_command
        try:
            with terminal.capture() as (stdout, _):
                ret = pickman.main(['compare'])
            self.assertEqual(ret, 0)
            # Filter out database migration messages
            output_lines = [l for l in stdout.getvalue().splitlines()
                            if not l.startswith(('Update database',
                                                'Creating'))]
            lines = iter(output_lines)
            self.assertEqual('Commits in us/main not in ci/master: 10',
                             next(lines))
            self.assertEqual('', next(lines))
            self.assertEqual('Last common commit:', next(lines))
            self.assertEqual('  Hash:    abc', next(lines))
            self.assertEqual('  Subject: Subject', next(lines))
            self.assertEqual('  Date:    2024-01-01 00:00:00 -0000',
                             next(lines))
            self.assertRaises(StopIteration, next, lines)
        finally:
            command.TEST_RESULT = None
            control.DB_FNAME = old_db_fname
            if os.path.exists(db_path):
                os.unlink(db_path)
            database.Database.instances.clear()


class TestDatabase(unittest.TestCase):
    """Tests for Database class."""

    def setUp(self):
        """Set up test fixtures."""
        fd, self.db_path = tempfile.mkstemp(suffix='.db')
        os.close(fd)
        os.unlink(self.db_path)  # Remove so database creates it fresh
        database.Database.instances.clear()

    def tearDown(self):
        """Clean up test fixtures."""
        if os.path.exists(self.db_path):
            os.unlink(self.db_path)
        database.Database.instances.clear()

    def test_create_database(self):
        """Test creating a new database."""
        with terminal.capture():
            dbs = database.Database(self.db_path)
            dbs.start()
            self.assertTrue(dbs.is_open)
            self.assertEqual(dbs.get_schema_version(), database.LATEST)
            dbs.close()

    def test_source_get_empty(self):
        """Test getting source from empty database."""
        with terminal.capture():
            dbs = database.Database(self.db_path)
            dbs.start()
            result = dbs.source_get('us/next')
            self.assertIsNone(result)
            dbs.close()

    def test_source_set_and_get(self):
        """Test setting and getting source commit."""
        with terminal.capture():
            dbs = database.Database(self.db_path)
            dbs.start()
            dbs.source_set('us/next', 'abc123def456')
            dbs.commit()
            result = dbs.source_get('us/next')
            self.assertEqual(result, 'abc123def456')
            dbs.close()

    def test_source_update(self):
        """Test updating source commit."""
        with terminal.capture():
            dbs = database.Database(self.db_path)
            dbs.start()
            dbs.source_set('us/next', 'abc123')
            dbs.commit()
            dbs.source_set('us/next', 'def456')
            dbs.commit()
            result = dbs.source_get('us/next')
            self.assertEqual(result, 'def456')
            dbs.close()

    def test_get_instance(self):
        """Test get_instance returns same database."""
        with terminal.capture():
            dbs1, created1 = database.Database.get_instance(self.db_path)
            dbs1.start()
            dbs2, created2 = database.Database.get_instance(self.db_path)
            self.assertTrue(created1)
            self.assertFalse(created2)
            self.assertIs(dbs1, dbs2)
            dbs1.close()

    def test_duplicate_database_error(self):
        """Test creating duplicate database raises error."""
        with terminal.capture():
            dbs = database.Database(self.db_path)
            dbs.start()
            with self.assertRaises(ValueError) as ctx:
                database.Database(self.db_path)
            self.assertIn('already a database', str(ctx.exception))
            dbs.close()

    def test_open_already_open_error(self):
        """Test opening already open database raises error."""
        with terminal.capture():
            dbs = database.Database(self.db_path)
            dbs.start()
            with self.assertRaises(ValueError) as ctx:
                dbs.open_it()
            self.assertIn('Already open', str(ctx.exception))
            dbs.close()

    def test_close_already_closed_error(self):
        """Test closing already closed database raises error."""
        with terminal.capture():
            dbs = database.Database(self.db_path)
            dbs.start()
            dbs.close()
            with self.assertRaises(ValueError) as ctx:
                dbs.close()
            self.assertIn('Already closed', str(ctx.exception))

    def test_rollback(self):
        """Test rollback discards uncommitted changes."""
        with terminal.capture():
            dbs = database.Database(self.db_path)
            dbs.start()
            dbs.source_set('us/next', 'abc123')
            dbs.commit()

            # Make a change but don't commit
            dbs.source_set('us/next', 'def456')
            # Rollback should discard the change
            dbs.rollback()

            result = dbs.source_get('us/next')
            self.assertEqual(result, 'abc123')
            dbs.close()

    def test_source_get_all(self):
        """Test getting all sources."""
        with terminal.capture():
            dbs = database.Database(self.db_path)
            dbs.start()

            # Empty initially
            self.assertEqual(dbs.source_get_all(), [])

            # Add some sources
            dbs.source_set('branch-a', 'abc123')
            dbs.source_set('branch-b', 'def456')
            dbs.commit()

            # Should be sorted by name
            sources = dbs.source_get_all()
            self.assertEqual(len(sources), 2)
            self.assertEqual(sources[0], ('branch-a', 'abc123'))
            self.assertEqual(sources[1], ('branch-b', 'def456'))
            dbs.close()

    def test_schema_version_readonly_raises(self):
        """Test that a read-only database raises instead of returning 0.

        Previously get_schema_version() caught all OperationalError and
        returned 0, which caused migrate_to() to re-create all tables on
        top of an existing (read-only) database, wiping the data.
        """
        with terminal.capture():
            dbs = database.Database(self.db_path)
            dbs.start()
            dbs.source_set('us/next', 'abc123')
            dbs.commit()

            # Simulate a read-only error by replacing the cursor
            real_cur = dbs.cur
            mock_cur = mock.MagicMock()
            mock_cur.execute.side_effect = sqlite3.OperationalError(
                'attempt to write a readonly database')
            dbs.cur = mock_cur
            with self.assertRaises(sqlite3.OperationalError):
                dbs.get_schema_version()
            dbs.cur = real_cur
            dbs.close()

    def test_schema_version_missing_table_returns_zero(self):
        """Test that a missing schema_version table returns 0."""
        with terminal.capture():
            dbs = database.Database(self.db_path)
            dbs.open_it()
            # Fresh database has no tables, should return 0
            self.assertEqual(dbs.get_schema_version(), 0)
            dbs.close()


class TestDatabaseCommit(unittest.TestCase):
    """Tests for Database commit functions."""

    def setUp(self):
        """Set up test fixtures."""
        fd, self.db_path = tempfile.mkstemp(suffix='.db')
        os.close(fd)
        os.unlink(self.db_path)
        database.Database.instances.clear()

    def tearDown(self):
        """Clean up test fixtures."""
        if os.path.exists(self.db_path):
            os.unlink(self.db_path)
        database.Database.instances.clear()

    def test_commit_add_and_get(self):
        """Test adding and getting a commit."""
        with terminal.capture():
            dbs = database.Database(self.db_path)
            dbs.start()

            # First add a source
            dbs.source_set('us/next', 'base123')
            dbs.commit()
            source_id = dbs.source_get_id('us/next')

            # Add a commit
            dbs.commit_add('abc123def456', source_id, 'Test subject',
                           'Author Name')
            dbs.commit()

            # Get the commit
            result = dbs.commit_get('abc123def456')
            self.assertIsNotNone(result)
            self.assertEqual(result[1], 'abc123def456')  # chash
            self.assertEqual(result[2], source_id)  # source_id
            self.assertIsNone(result[3])  # mergereq_id
            self.assertEqual(result[4], 'Test subject')  # subject
            self.assertEqual(result[5], 'Author Name')  # author
            self.assertEqual(result[6], 'pending')  # status
            dbs.close()

    def test_commit_get_not_found(self):
        """Test getting a non-existent commit."""
        with terminal.capture():
            dbs = database.Database(self.db_path)
            dbs.start()
            result = dbs.commit_get('nonexistent')
            self.assertIsNone(result)
            dbs.close()

    def test_commit_get_by_source(self):
        """Test getting commits by source."""
        with terminal.capture():
            dbs = database.Database(self.db_path)
            dbs.start()

            # Add a source
            dbs.source_set('us/next', 'base123')
            dbs.commit()
            source_id = dbs.source_get_id('us/next')

            # Add commits
            dbs.commit_add('commit1', source_id, 'Subject 1', 'Author 1')
            dbs.commit_add('commit2', source_id, 'Subject 2', 'Author 2',
                           status='applied')
            dbs.commit_add('commit3', source_id, 'Subject 3', 'Author 3')
            dbs.commit()

            # Get all commits for source
            commits = dbs.commit_get_by_source(source_id)
            self.assertEqual(len(commits), 3)

            # Get only pending commits
            pending = dbs.commit_get_by_source(source_id, status='pending')
            self.assertEqual(len(pending), 2)

            # Get only applied commits
            applied = dbs.commit_get_by_source(source_id, status='applied')
            self.assertEqual(len(applied), 1)
            self.assertEqual(applied[0][1], 'commit2')
            dbs.close()

    def test_commit_set_status(self):
        """Test updating commit status."""
        with terminal.capture():
            dbs = database.Database(self.db_path)
            dbs.start()

            dbs.source_set('us/next', 'base123')
            dbs.commit()
            source_id = dbs.source_get_id('us/next')

            dbs.commit_add('abc123', source_id, 'Subject', 'Author')
            dbs.commit()

            # Update status
            dbs.commit_set_status('abc123', 'applied')
            dbs.commit()

            result = dbs.commit_get('abc123')
            self.assertEqual(result[6], 'applied')
            dbs.close()

    def test_commit_set_status_with_cherry_hash(self):
        """Test updating commit status with cherry hash."""
        with terminal.capture():
            dbs = database.Database(self.db_path)
            dbs.start()

            dbs.source_set('us/next', 'base123')
            dbs.commit()
            source_id = dbs.source_get_id('us/next')

            dbs.commit_add('abc123', source_id, 'Subject', 'Author')
            dbs.commit()

            # Update status with cherry hash
            dbs.commit_set_status('abc123', 'applied', cherry_hash='xyz789')
            dbs.commit()

            result = dbs.commit_get('abc123')
            self.assertEqual(result[6], 'applied')
            self.assertEqual(result[7], 'xyz789')  # cherry_hash
            dbs.close()

    def test_source_get_id(self):
        """Test getting source id by name."""
        with terminal.capture():
            dbs = database.Database(self.db_path)
            dbs.start()

            # Not found initially
            self.assertIsNone(dbs.source_get_id('us/next'))

            # Add source and get id
            dbs.source_set('us/next', 'abc123')
            dbs.commit()

            source_id = dbs.source_get_id('us/next')
            self.assertIsNotNone(source_id)
            self.assertIsInstance(source_id, int)
            dbs.close()


class TestDatabaseMergereq(unittest.TestCase):
    """Tests for Database mergereq functions."""

    def setUp(self):
        """Set up test fixtures."""
        fd, self.db_path = tempfile.mkstemp(suffix='.db')
        os.close(fd)
        os.unlink(self.db_path)
        database.Database.instances.clear()

    def tearDown(self):
        """Clean up test fixtures."""
        if os.path.exists(self.db_path):
            os.unlink(self.db_path)
        database.Database.instances.clear()

    def test_mergereq_add_and_get(self):
        """Test adding and getting a merge request."""
        with terminal.capture():
            dbs = database.Database(self.db_path)
            dbs.start()

            # Add a source
            dbs.source_set('us/next', 'base123')
            dbs.commit()
            source_id = dbs.source_get_id('us/next')

            # Add a merge request
            dbs.mergereq_add(source_id, 'cherry-abc123', 42, 'open',
                             TEST_MR_42_URL, '2025-01-15')
            dbs.commit()

            # Get the merge request
            result = dbs.mergereq_get(42)
            self.assertIsNotNone(result)
            self.assertEqual(result[1], source_id)  # source_id
            self.assertEqual(result[2], 'cherry-abc123')  # branch_name
            self.assertEqual(result[3], 42)  # mr_id
            self.assertEqual(result[4], 'open')  # status
            self.assertEqual(result[5], TEST_MR_42_URL)  # url
            self.assertEqual(result[6], '2025-01-15')  # created_at
            dbs.close()

    def test_mergereq_get_not_found(self):
        """Test getting a non-existent merge request."""
        with terminal.capture():
            dbs = database.Database(self.db_path)
            dbs.start()
            result = dbs.mergereq_get(999)
            self.assertIsNone(result)
            dbs.close()

    def test_mergereq_get_by_source(self):
        """Test getting merge requests by source."""
        with terminal.capture():
            dbs = database.Database(self.db_path)
            dbs.start()

            # Add a source
            dbs.source_set('us/next', 'base123')
            dbs.commit()
            source_id = dbs.source_get_id('us/next')

            # Add merge requests
            dbs.mergereq_add(source_id, 'branch-1', 1, 'open',
                             TEST_MR_1_URL, '2025-01-01')
            dbs.mergereq_add(source_id, 'branch-2', 2, 'merged',
                             'https://gitlab.com/mr/2', '2025-01-02')
            dbs.mergereq_add(source_id, 'branch-3', 3, 'open',
                             'https://gitlab.com/mr/3', '2025-01-03')
            dbs.commit()

            # Get all merge requests for source
            mrs = dbs.mergereq_get_by_source(source_id)
            self.assertEqual(len(mrs), 3)

            # Get only open merge requests
            open_mrs = dbs.mergereq_get_by_source(source_id, status='open')
            self.assertEqual(len(open_mrs), 2)

            # Get only merged
            merged = dbs.mergereq_get_by_source(source_id, status='merged')
            self.assertEqual(len(merged), 1)
            self.assertEqual(merged[0][3], 2)  # mr_id
            dbs.close()

    def test_mergereq_set_status(self):
        """Test updating merge request status."""
        with terminal.capture():
            dbs = database.Database(self.db_path)
            dbs.start()

            dbs.source_set('us/next', 'base123')
            dbs.commit()
            source_id = dbs.source_get_id('us/next')

            dbs.mergereq_add(source_id, 'branch-1', 42, 'open',
                             TEST_MR_42_URL, '2025-01-15')
            dbs.commit()

            # Update status
            dbs.mergereq_set_status(42, 'merged')
            dbs.commit()

            result = dbs.mergereq_get(42)
            self.assertEqual(result[4], 'merged')
            dbs.close()


class TestDatabaseCommitMergereq(unittest.TestCase):
    """Tests for commit-mergereq relationship."""

    def setUp(self):
        """Set up test fixtures."""
        fd, self.db_path = tempfile.mkstemp(suffix='.db')
        os.close(fd)
        os.unlink(self.db_path)
        database.Database.instances.clear()

    def tearDown(self):
        """Clean up test fixtures."""
        if os.path.exists(self.db_path):
            os.unlink(self.db_path)
        database.Database.instances.clear()

    def test_commit_set_mergereq(self):
        """Test setting merge request for a commit."""
        with terminal.capture():
            dbs = database.Database(self.db_path)
            dbs.start()

            # Add source
            dbs.source_set('us/next', 'base123')
            dbs.commit()
            source_id = dbs.source_get_id('us/next')

            # Add merge request
            dbs.mergereq_add(source_id, 'branch-1', 42, 'open',
                             TEST_MR_42_URL, '2025-01-15')
            dbs.commit()
            mr = dbs.mergereq_get(42)
            mr_id = mr[0]  # id field

            # Add commit without mergereq
            dbs.commit_add('abc123', source_id, 'Subject', 'Author')
            dbs.commit()

            # Set mergereq
            dbs.commit_set_mergereq('abc123', mr_id)
            dbs.commit()

            result = dbs.commit_get('abc123')
            self.assertEqual(result[3], mr_id)  # mergereq_id
            dbs.close()

    def test_commit_get_by_mergereq(self):
        """Test getting commits by merge request."""
        with terminal.capture():
            dbs = database.Database(self.db_path)
            dbs.start()

            # Add source
            dbs.source_set('us/next', 'base123')
            dbs.commit()
            source_id = dbs.source_get_id('us/next')

            # Add merge request
            dbs.mergereq_add(source_id, 'branch-1', 42, 'open',
                             TEST_MR_42_URL, '2025-01-15')
            dbs.commit()
            mr = dbs.mergereq_get(42)
            mr_id = mr[0]

            # Add commits with mergereq_id
            dbs.commit_add('commit1', source_id, 'Subject 1', 'Author 1',
                           mergereq_id=mr_id)
            dbs.commit_add('commit2', source_id, 'Subject 2', 'Author 2',
                           mergereq_id=mr_id)
            dbs.commit_add('commit3', source_id, 'Subject 3', 'Author 3')
            dbs.commit()

            # Get commits for merge request
            commits = dbs.commit_get_by_mergereq(mr_id)
            self.assertEqual(len(commits), 2)
            hashes = [c[1] for c in commits]
            self.assertIn('commit1', hashes)
            self.assertIn('commit2', hashes)
            self.assertNotIn('commit3', hashes)
            dbs.close()


class TestDatabaseComment(unittest.TestCase):
    """Tests for Database comment functions."""

    def setUp(self):
        """Set up test fixtures."""
        fd, self.db_path = tempfile.mkstemp(suffix='.db')
        os.close(fd)
        os.unlink(self.db_path)

    def tearDown(self):
        """Clean up test fixtures."""
        if os.path.exists(self.db_path):
            os.unlink(self.db_path)
        database.Database.instances.clear()

    def test_comment_mark_and_check_processed(self):
        """Test marking and checking processed comments"""
        with terminal.capture():
            dbs = database.Database(self.db_path)
            dbs.start()

            # Comment should not be processed initially
            self.assertFalse(dbs.comment_is_processed(123, 456))

            # Mark as processed
            dbs.comment_mark_processed(123, 456)
            dbs.commit()

            # Now should be processed
            self.assertTrue(dbs.comment_is_processed(123, 456))

            # Different comment should not be processed
            self.assertFalse(dbs.comment_is_processed(123, 789))
            self.assertFalse(dbs.comment_is_processed(999, 456))

            dbs.close()

    def test_comment_get_processed(self):
        """Test getting all processed comments for an MR"""
        with terminal.capture():
            dbs = database.Database(self.db_path)
            dbs.start()

            # Mark several comments as processed
            dbs.comment_mark_processed(100, 1)
            dbs.comment_mark_processed(100, 2)
            dbs.comment_mark_processed(100, 3)
            dbs.comment_mark_processed(200, 10)  # Different MR
            dbs.commit()

            # Get processed for MR 100
            processed = dbs.comment_get_processed(100)
            self.assertEqual(len(processed), 3)
            self.assertIn(1, processed)
            self.assertIn(2, processed)
            self.assertIn(3, processed)
            self.assertNotIn(10, processed)

            # Get processed for MR 200
            processed = dbs.comment_get_processed(200)
            self.assertEqual(len(processed), 1)
            self.assertIn(10, processed)

            dbs.close()

    def test_comment_mark_processed_idempotent(self):
        """Test that marking same comment twice doesn't fail"""
        with terminal.capture():
            dbs = database.Database(self.db_path)
            dbs.start()

            # Mark same comment twice (should not raise)
            dbs.comment_mark_processed(123, 456)
            dbs.comment_mark_processed(123, 456)
            dbs.commit()

            # Should still be processed
            self.assertTrue(dbs.comment_is_processed(123, 456))

            dbs.close()


class TestDatabaseCiRun(unittest.TestCase):
    """Tests for Database ci_run functions."""

    def setUp(self):
        """Set up test fixtures."""
        fd, self.db_path = tempfile.mkstemp(suffix='.db')
        os.close(fd)
        os.unlink(self.db_path)

    def tearDown(self):
        """Clean up test fixtures."""
        if os.path.exists(self.db_path):
            os.unlink(self.db_path)
        database.Database.instances.clear()

    def test_cirun(self):
        """Test recording and reading pipelines with only some jobs"""
        with terminal.capture():
            dbs = database.Database(self.db_path)
            dbs.start()

            self.assertIsNone(dbs.cirun_latest(1))
            self.assertEqual([], dbs.cirun_since(1, 100))

            dbs.cirun_add(1, 101, 'aaa', 100, ['samus', 'Pine64+ (lwIP)'])
            dbs.cirun_add(2, 102, 'ccc', 90, ['rpi3'])
            dbs.cirun_add(1, 103, 'bbb', 100, ['samus'])
            dbs.cirun_add(1, 105, 'ddd', 104, ['snow'])
            dbs.commit()

            self.assertEqual(
                database.CiRun(105, 'ddd', 104, ['snow'], False),
                dbs.cirun_latest(1))
            self.assertEqual(
                [database.CiRun(101, 'aaa', 100, ['samus', 'Pine64+ (lwIP)'],
                                False),
                 database.CiRun(103, 'bbb', 100, ['samus'], False)],
                dbs.cirun_since(1, 100))

            dbs.cirun_set_reported(105)
            dbs.commit()
            self.assertTrue(dbs.cirun_latest(1).reported)
            self.assertFalse(dbs.cirun_latest(2).reported)
            dbs.close()


class TestDatabasePipelineFix(unittest.TestCase):
    """Tests for Database pipeline_fix functions."""

    def setUp(self):
        """Set up test fixtures."""
        fd, self.db_path = tempfile.mkstemp(suffix='.db')
        os.close(fd)
        os.unlink(self.db_path)

    def tearDown(self):
        """Clean up test fixtures."""
        if os.path.exists(self.db_path):
            os.unlink(self.db_path)
        database.Database.instances.clear()

    def test_pfix_add(self):
        """Test adding a pipeline fix record"""
        with terminal.capture():
            dbs = database.Database(self.db_path)
            dbs.start()

            dbs.pfix_add(123, 456, 1, 'success')
            dbs.commit()

            self.assertTrue(dbs.pfix_has(123, 456))

            dbs.close()

    def test_pfix_count(self):
        """Test counting pipeline fix attempts"""
        with terminal.capture():
            dbs = database.Database(self.db_path)
            dbs.start()

            self.assertEqual(dbs.pfix_count(123), 0)

            dbs.pfix_add(123, 100, 1, 'failure')
            dbs.pfix_add(123, 200, 2, 'success')
            dbs.commit()

            self.assertEqual(dbs.pfix_count(123), 2)
            # Different MR should have 0
            self.assertEqual(dbs.pfix_count(999), 0)

            # A pipeline left alone for shared failures is not an attempt
            dbs.pfix_add(123, 300, 0, 'shared')
            dbs.commit()
            self.assertTrue(dbs.pfix_has(123, 300))
            self.assertEqual(dbs.pfix_count(123), 2)

            dbs.close()

    def test_pfix_has(self):
        """Test checking if a pipeline was already handled"""
        with terminal.capture():
            dbs = database.Database(self.db_path)
            dbs.start()

            self.assertFalse(dbs.pfix_has(123, 456))

            dbs.pfix_add(123, 456, 1, 'success')
            dbs.commit()

            self.assertTrue(dbs.pfix_has(123, 456))
            # Different pipeline should not be handled
            self.assertFalse(dbs.pfix_has(123, 789))
            # Different MR should not be handled
            self.assertFalse(dbs.pfix_has(999, 456))

            dbs.close()

    def test_pfix_unique(self):
        """Test that duplicate mr_iid/pipeline_id pairs are ignored"""
        with terminal.capture():
            dbs = database.Database(self.db_path)
            dbs.start()

            dbs.pfix_add(123, 456, 1, 'failure')
            dbs.commit()

            # Adding same pair again should not raise (OR IGNORE)
            dbs.pfix_add(123, 456, 2, 'success')
            dbs.commit()

            # Count should still be 1 (second insert ignored)
            self.assertEqual(dbs.pfix_count(123), 1)

            dbs.close()


class TestListSources(unittest.TestCase):
    """Tests for list-sources command."""

    def setUp(self):
        """Set up test fixtures."""
        fd, self.db_path = tempfile.mkstemp(suffix='.db')
        os.close(fd)
        os.unlink(self.db_path)
        self.old_db_fname = control.DB_FNAME
        control.DB_FNAME = self.db_path
        database.Database.instances.clear()

    def tearDown(self):
        """Clean up test fixtures."""
        control.DB_FNAME = self.old_db_fname
        if os.path.exists(self.db_path):
            os.unlink(self.db_path)
        database.Database.instances.clear()

    def test_list_sources_empty(self):
        """Test list-sources with no sources"""
        args = argparse.Namespace(cmd='list-sources')
        with terminal.capture() as (stdout, _):
            ret = control.do_pickman(args)
        self.assertEqual(ret, 0)
        self.assertIn('No source branches tracked', stdout.getvalue())

    def test_list_sources(self):
        """Test list-sources with sources"""
        # Add some sources first
        with terminal.capture():
            dbs = database.Database(self.db_path)
            dbs.start()
            dbs.source_set('us/next', 'abc123def456')
            dbs.source_set('other/branch', 'def456abc789')
            dbs.commit()
            dbs.close()

        database.Database.instances.clear()
        args = argparse.Namespace(cmd='list-sources')
        with terminal.capture() as (stdout, _):
            ret = control.do_pickman(args)
        self.assertEqual(ret, 0)
        output = stdout.getvalue()
        self.assertIn('Tracked source branches:', output)
        self.assertIn('other/branch: def456abc789', output)
        self.assertIn('us/next: abc123def456', output)


class TestNextSet(unittest.TestCase):
    """Tests for next-set command."""

    def setUp(self):
        """Set up test fixtures."""
        fd, self.db_path = tempfile.mkstemp(suffix='.db')
        os.close(fd)
        os.unlink(self.db_path)
        self.old_db_fname = control.DB_FNAME
        control.DB_FNAME = self.db_path
        database.Database.instances.clear()

    def tearDown(self):
        """Clean up test fixtures."""
        control.DB_FNAME = self.old_db_fname
        if os.path.exists(self.db_path):
            os.unlink(self.db_path)
        database.Database.instances.clear()
        command.TEST_RESULT = None

    def test_next_set_source_not_found(self):
        """Test next-set with unknown source"""
        # Create empty database first
        with terminal.capture():
            dbs = database.Database(self.db_path)
            dbs.start()
            dbs.close()

        database.Database.instances.clear()

        args = argparse.Namespace(cmd='next-set', source='unknown')
        with terminal.capture() as (_, stderr):
            ret = control.do_pickman(args)
        self.assertEqual(ret, 1)
        # Error goes to stderr
        self.assertIn("Source 'unknown' not found", stderr.getvalue())

    def test_next_set_no_commits(self):
        """Test next-set with no new commits"""
        # Add source to database
        with terminal.capture():
            dbs = database.Database(self.db_path)
            dbs.start()
            dbs.source_set('us/next', 'abc123')
            dbs.commit()
            dbs.close()

        database.Database.instances.clear()

        # Mock git log returning empty
        command.TEST_RESULT = command.CommandResult(stdout='')

        args = argparse.Namespace(cmd='next-set', source='us/next')
        with terminal.capture() as (stdout, _):
            ret = control.do_pickman(args)
        self.assertEqual(ret, 0)
        self.assertIn('No new commits to cherry-pick', stdout.getvalue())

    def test_next_set_with_merge(self):
        """Test next-set finding commits up to merge"""
        # Add source to database
        with terminal.capture():
            dbs = database.Database(self.db_path)
            dbs.start()
            dbs.source_set('us/next', 'abc123')
            dbs.commit()
            dbs.close()

        database.Database.instances.clear()

        # First-parent log (to find next merge on mainline)
        fp_log_output = (
            'aaa111|aaa111a|Author 1|First commit|abc123\n'
            'bbb222|bbb222b|Author 2|Second commit|aaa111\n'
            'ccc333|ccc333c|Author 3|Merge branch feature|bbb222 ddd444\n'
            'eee555|eee555e|Author 4|After merge|ccc333\n'
        )
        # Full log (to get all commits up to the merge)
        full_log_output = (
            'aaa111|aaa111a|Author 1|First commit|abc123\n'
            'bbb222|bbb222b|Author 2|Second commit|aaa111\n'
            'ccc333|ccc333c|Author 3|Merge branch feature|bbb222 ddd444\n'
        )

        def mock_git(pipe_list):
            cmd = pipe_list[0] if pipe_list else []
            if '--first-parent' in cmd and '--merges' in cmd:
                # detect_sub_merges: no sub-merges
                return command.CommandResult(stdout='')
            if '--first-parent' in cmd:
                return command.CommandResult(stdout=fp_log_output)
            if 'rev-parse' in cmd:
                # detect_sub_merges: return two parents (it's a merge)
                return command.CommandResult(stdout='bbb222\nddd444\n')
            return command.CommandResult(stdout=full_log_output)

        command.TEST_RESULT = mock_git

        args = argparse.Namespace(cmd='next-set', source='us/next')
        with terminal.capture() as (stdout, _):
            ret = control.do_pickman(args)
        self.assertEqual(ret, 0)
        output = stdout.getvalue()
        self.assertIn('Next set from us/next (3 commits):', output)
        self.assertIn('aaa111a First commit', output)
        self.assertIn('bbb222b Second commit', output)
        self.assertIn('ccc333c Merge branch feature', output)
        # Should not include commits after the merge
        self.assertNotIn('eee555e', output)

    def test_next_set_no_merge(self):
        """Test next-set with no merge commit found"""
        # Add source to database
        with terminal.capture():
            dbs = database.Database(self.db_path)
            dbs.start()
            dbs.source_set('us/next', 'abc123')
            dbs.commit()
            dbs.close()

        database.Database.instances.clear()

        # Mock git log without merge commits
        log_output = (
            'aaa111|aaa111a|Author 1|First commit|abc123\n'
            'bbb222|bbb222b|Author 2|Second commit|aaa111\n'
        )
        command.TEST_RESULT = command.CommandResult(stdout=log_output)

        args = argparse.Namespace(cmd='next-set', source='us/next')
        with terminal.capture() as (stdout, _):
            ret = control.do_pickman(args)
        self.assertEqual(ret, 0)
        output = stdout.getvalue()
        self.assertIn('Remaining commits from us/next (2 commits, '
                      'no merge found):', output)
        self.assertIn('aaa111a First commit', output)
        self.assertIn('bbb222b Second commit', output)


class TestNextMerges(unittest.TestCase):
    """Tests for next-merges command."""

    def setUp(self):
        """Set up test fixtures."""
        fd, self.db_path = tempfile.mkstemp(suffix='.db')
        os.close(fd)
        os.unlink(self.db_path)
        self.old_db_fname = control.DB_FNAME
        control.DB_FNAME = self.db_path
        database.Database.instances.clear()

    def tearDown(self):
        """Clean up test fixtures."""
        control.DB_FNAME = self.old_db_fname
        if os.path.exists(self.db_path):
            os.unlink(self.db_path)
        database.Database.instances.clear()
        command.TEST_RESULT = None

    def _make_simple_merge_mock(self, log_output):
        """Create a mock handler for merges with no sub-merges"""
        def mock_git(pipe_list):
            cmd = pipe_list[0] if pipe_list else []
            # Initial merge listing
            if '--reverse' in cmd and '--format=%H|%h|%s' in cmd:
                return command.CommandResult(stdout=log_output)
            # Sub-merge detection: no sub-merges
            if '--first-parent' in cmd and '--merges' in cmd:
                return command.CommandResult(stdout='')
            # Parent lookup for detect_sub_merges
            if 'rev-parse' in cmd:
                return command.CommandResult(
                    stdout='parent1\nparent2\n')
            return command.CommandResult(stdout='')
        return mock_git

    def test_next_merges(self):
        """Test next-merges shows upcoming merges"""
        # Add source to database
        with terminal.capture():
            dbs = database.Database(self.db_path)
            dbs.start()
            dbs.source_set('us/next', 'abc123')
            dbs.commit()
            dbs.close()

        database.Database.instances.clear()

        log_output = (
            'aaa111|aaa111a|Merge branch feature-1\n'
            'bbb222|bbb222b|Merge branch feature-2\n'
            'ccc333|ccc333c|Merge branch feature-3\n'
        )
        command.TEST_RESULT = self._make_simple_merge_mock(log_output)

        args = argparse.Namespace(cmd='next-merges', source='us/next', count=10)
        with terminal.capture() as (stdout, _):
            ret = control.do_pickman(args)
        self.assertEqual(ret, 0)
        output = stdout.getvalue()
        self.assertIn('3 from 3 first-parent', output)
        self.assertIn('1. aaa111a Merge branch feature-1', output)
        self.assertIn('2. bbb222b Merge branch feature-2', output)
        self.assertIn('3. ccc333c Merge branch feature-3', output)

    def test_next_merges_with_count(self):
        """Test next-merges respects count parameter"""
        # Add source to database
        with terminal.capture():
            dbs = database.Database(self.db_path)
            dbs.start()
            dbs.source_set('us/next', 'abc123')
            dbs.commit()
            dbs.close()

        database.Database.instances.clear()

        log_output = (
            'aaa111|aaa111a|Merge branch feature-1\n'
            'bbb222|bbb222b|Merge branch feature-2\n'
            'ccc333|ccc333c|Merge branch feature-3\n'
        )
        command.TEST_RESULT = self._make_simple_merge_mock(log_output)

        args = argparse.Namespace(cmd='next-merges', source='us/next', count=2)
        with terminal.capture() as (stdout, _):
            ret = control.do_pickman(args)
        self.assertEqual(ret, 0)
        output = stdout.getvalue()
        self.assertIn('2 from 2 first-parent', output)
        self.assertIn('1. aaa111a', output)
        self.assertIn('2. bbb222b', output)
        self.assertNotIn('3. ccc333c', output)

    def test_next_merges_expands_mega_merge(self):
        """Test next-merges expands mega-merges into sub-merges"""
        with terminal.capture():
            dbs = database.Database(self.db_path)
            dbs.start()
            dbs.source_set('us/next', 'abc123')
            dbs.commit()
            dbs.close()

        database.Database.instances.clear()

        def mock_git(pipe_list):
            cmd = pipe_list[0] if pipe_list else []
            cmd_str = ' '.join(cmd)
            # Initial merge listing - one mega-merge
            if '--reverse' in cmd and '--format=%H|%h|%s' in cmd:
                return command.CommandResult(
                    stdout='mega111|mega111a|Merge branch next\n')
            # Parent lookup
            if 'rev-parse' in cmd and '^@' in cmd_str:
                return command.CommandResult(
                    stdout='first_parent\nsecond_parent\n')
            # Sub-merge detection on second parent chain
            if ('--first-parent' in cmd and '--merges' in cmd
                    and '--format=%H' in cmd):
                return command.CommandResult(
                    stdout='sub_aaa\nsub_bbb\n')
            # Sub-merge detail lookup
            if 'log' in cmd and '-1' in cmd and '--format=%h|%s' in cmd:
                if 'sub_aaa' in cmd_str:
                    return command.CommandResult(
                        stdout='sub_aaa1|Merge feature-A\n')
                if 'sub_bbb' in cmd_str:
                    return command.CommandResult(
                        stdout='sub_bbb1|Merge feature-B\n')
            return command.CommandResult(stdout='')

        command.TEST_RESULT = mock_git

        args = argparse.Namespace(cmd='next-merges', source='us/next', count=10)
        with terminal.capture() as (stdout, _):
            ret = control.do_pickman(args)
        self.assertEqual(ret, 0)
        output = stdout.getvalue()
        self.assertIn('2 from 1 first-parent', output)
        self.assertIn('mega111a Merge branch next', output)
        self.assertIn('2 sub-merges', output)
        self.assertIn('1. sub_aaa1 Merge feature-A', output)
        self.assertIn('2. sub_bbb1 Merge feature-B', output)

    def test_next_merges_no_merges(self):
        """Test next-merges with no merges remaining"""
        # Add source to database
        with terminal.capture():
            dbs = database.Database(self.db_path)
            dbs.start()
            dbs.source_set('us/next', 'abc123')
            dbs.commit()
            dbs.close()

        database.Database.instances.clear()

        command.TEST_RESULT = command.CommandResult(stdout='')

        args = argparse.Namespace(cmd='next-merges', source='us/next', count=10)
        with terminal.capture() as (stdout, _):
            ret = control.do_pickman(args)
        self.assertEqual(ret, 0)
        self.assertIn('No merges remaining', stdout.getvalue())


class TestMissed(unittest.TestCase):
    """Tests for the missed command"""

    def setUp(self):
        """Set up a repo where pickman starts part-way along the history

        The mainline has a merge of 'early' from before pickman started, then
        a merge of 'feat', whose first commit is the oldest in the database,
        though it is not descended from the earlier merge. Two commits on the
        mainline are never considered, one of which ci/master has by subject.
        """
        self.test_dir = tempfile.mkdtemp()
        self.orig_dir = os.getcwd()
        database.Database.instances.clear()
        repo = self.test_dir
        _git_init(repo)
        os.chdir(repo)
        self.base = self._commit('base')
        _git(repo, 'checkout', '-q', '-b', 'feat')
        self.first = self._commit('feat: First')
        second = self._commit('feat: Second')
        _git(repo, 'checkout', '-q', '-b', 'early', 'master')
        self._commit('early: Old')
        _git(repo, 'checkout', '-q', 'master')
        _git(repo, 'merge', '-q', '--no-ff', '-m', 'Merge early', 'early')
        self.early = _git(repo, 'rev-parse', 'HEAD')
        _git(repo, 'merge', '-q', '--no-ff', '-m', 'Merge feat', 'feat')
        self._commit('serial: Fix it')
        self._commit('ram: Fix it')
        last = self._commit('Prepare v1')
        _git(repo, 'checkout', '-q', '-b', 'ci', self.base)
        self._commit('ram: Fix it')
        _git(repo, 'update-ref', 'refs/remotes/ci/master', 'HEAD')
        self.ci_only = _git(repo, 'rev-parse', 'HEAD')

        self.dbs = database.Database(os.path.join(repo, 'pickman.db'))
        self.dbs.start()
        self.dbs.source_set('us/next', second)
        self.dbs.source_set('us/main', last)
        for chash, source in ((self.first, 'us/next'), (second, 'us/next'),
                              (last, 'us/main')):
            self.dbs.commit_add(chash, self.dbs.source_get_id(source),
                                'subject', 'author', status='applied')
        self.dbs.commit()

    def tearDown(self):
        """Remove the repo"""
        self.dbs.close()
        database.Database.instances.clear()
        os.chdir(self.orig_dir)
        shutil.rmtree(self.test_dir)

    def _commit(self, subject):
        """Add an empty commit and return its hash"""
        _git(self.test_dir, 'commit', '-q', '--allow-empty', '-m', subject)
        return _git(self.test_dir, 'rev-parse', 'HEAD')

    def _run(self, source='us/main'):
        """Run the command, returning the exit code and output"""
        args = argparse.Namespace(cmd='missed', source=source)
        tout.init(tout.INFO)
        try:
            with terminal.capture() as (stdout, stderr):
                ret = control.do_missed(args, self.dbs)
        finally:
            tout.init(tout.WARNING)
        return ret, stdout.getvalue() + stderr.getvalue()

    def test_db(self):
        """Test the database functions which the check uses"""
        self.assertEqual(3, len(self.dbs.commit_get_hashes()))
        self.assertIn(self.first, self.dbs.commit_get_hashes())
        self.assertEqual(self.first, self.dbs.commit_get_oldest()[0])
        self.assertEqual(2, len(self.dbs.commit_get_oldest()))

    def test_start(self):
        """Test finding the commit before pickman started"""
        last = self.dbs.source_get('us/main')
        self.assertEqual(self.early,
                         control.missed_start([self.first], last))
        self.assertEqual(self.early, control.missed_start(
            [self.ci_only, self.first], last))
        self.assertIsNone(control.missed_start([self.ci_only], last))

        # The root commit has nothing before it
        self.assertEqual(self.base, control.missed_start([self.base], last))

    def test_missed(self):
        """Test reporting the commits which were never considered"""
        ret, out = self._run()
        self.assertEqual(0, ret)
        self.assertIn('2 commit(s) from us/main have no row', out)
        self.assertNotIn('early: Old', out)
        self.assertNotIn('feat:', out)
        self.assertNotIn('Prepare v1', out)
        not_on, already = out.split('Already on ci/master (by subject):')
        self.assertIn('Not on ci/master (by subject):', not_on)
        self.assertIn('serial: Fix it', not_on)
        self.assertNotIn('ram: Fix it', not_on)
        self.assertIn('ram: Fix it', already)

        # With neither on ci/master, there is no heading for that
        _git(self.test_dir, 'update-ref', 'refs/remotes/ci/master', self.base)
        _, out = self._run()
        self.assertIn('Not on ci/master', out)
        self.assertNotIn('Already on', out)

    def test_none_missed(self):
        """Test the report when every commit has a row"""
        for subject in ('serial: Fix it', 'ram: Fix it'):
            chash = _git(self.test_dir, 'log', '-1', '--format=%H',
                         f'--grep={subject}', 'master')
            self.dbs.commit_add(chash, 1, subject, 'author')
        ret, out = self._run()
        self.assertEqual(0, ret)
        self.assertIn('Every commit from us/main has a row', out)

    def test_errors(self):
        """Test an unknown source and one which pickman never started on"""
        ret, out = self._run('us/other')
        self.assertEqual(1, ret)
        self.assertIn("Source 'us/other' not found", out)

        self.dbs.source_set('ci', self.ci_only)
        self.dbs.execute('DELETE FROM pcommit WHERE chash = ?',
                         (self.first,))
        ret, out = self._run('ci')
        self.assertEqual(1, ret)
        self.assertIn("Cannot find where pickman started on 'ci'", out)


class TestCountMerges(unittest.TestCase):
    """Tests for count-merges command."""

    def setUp(self):
        """Set up test fixtures."""
        fd, self.db_path = tempfile.mkstemp(suffix='.db')
        os.close(fd)
        os.unlink(self.db_path)
        self.old_db_fname = control.DB_FNAME
        control.DB_FNAME = self.db_path
        database.Database.instances.clear()

    def tearDown(self):
        """Clean up test fixtures."""
        control.DB_FNAME = self.old_db_fname
        if os.path.exists(self.db_path):
            os.unlink(self.db_path)
        database.Database.instances.clear()
        command.TEST_RESULT = None

    def test_count_merges(self):
        """Test count-merges shows total remaining"""
        # Add source to database
        with terminal.capture():
            dbs = database.Database(self.db_path)
            dbs.start()
            dbs.source_set('us/next', 'abc123')
            dbs.commit()
            dbs.close()

        database.Database.instances.clear()

        # Mock git log with merge commits (oneline format)
        log_output = (
            'aaa111a Merge branch feature-1\n'
            'bbb222b Merge branch feature-2\n'
            'ccc333c Merge branch feature-3\n'
        )
        command.TEST_RESULT = command.CommandResult(stdout=log_output)

        args = argparse.Namespace(cmd='count-merges', source='us/next')
        with terminal.capture() as (stdout, _):
            ret = control.do_pickman(args)
        self.assertEqual(ret, 0)
        self.assertIn('3 merges remaining from us/next', stdout.getvalue())

    def test_count_merges_none(self):
        """Test count-merges with no merges remaining"""
        # Add source to database
        with terminal.capture():
            dbs = database.Database(self.db_path)
            dbs.start()
            dbs.source_set('us/next', 'abc123')
            dbs.commit()
            dbs.close()

        database.Database.instances.clear()

        command.TEST_RESULT = command.CommandResult(stdout='')

        args = argparse.Namespace(cmd='count-merges', source='us/next')
        with terminal.capture() as (stdout, _):
            ret = control.do_pickman(args)
        self.assertEqual(ret, 0)
        self.assertIn('0 merges remaining', stdout.getvalue())

    def test_count_merges_source_not_found(self):
        """Test count-merges with unknown source"""
        # Create empty database
        with terminal.capture():
            dbs = database.Database(self.db_path)
            dbs.start()
            dbs.close()

        database.Database.instances.clear()

        args = argparse.Namespace(cmd='count-merges', source='unknown')
        with terminal.capture() as (_, stderr):
            ret = control.do_pickman(args)
        self.assertEqual(ret, 1)
        self.assertIn("Source 'unknown' not found", stderr.getvalue())


class TestGetNextCommits(unittest.TestCase):
    """Tests for get_next_commits function."""

    def setUp(self):
        """Set up test fixtures."""
        fd, self.db_path = tempfile.mkstemp(suffix='.db')
        os.close(fd)
        os.unlink(self.db_path)
        self.old_db_fname = control.DB_FNAME
        control.DB_FNAME = self.db_path
        database.Database.instances.clear()

    def tearDown(self):
        """Clean up test fixtures."""
        control.DB_FNAME = self.old_db_fname
        if os.path.exists(self.db_path):
            os.unlink(self.db_path)
        database.Database.instances.clear()
        command.TEST_RESULT = None

    def test_get_next_commits_source_not_found(self):
        """Test get_next_commits with unknown source"""
        with terminal.capture():
            dbs = database.Database(self.db_path)
            dbs.start()
            info, err = control.get_next_commits(dbs, 'unknown')
            self.assertIsNone(info)
            self.assertIn('not found', err)
            dbs.close()

    def test_get_next_commits_with_merge(self):
        """Test get_next_commits finding commits up to merge"""
        with terminal.capture():
            dbs = database.Database(self.db_path)
            dbs.start()
            dbs.source_set('us/next', 'abc123')
            dbs.commit()

            # First-parent log (to find next merge on mainline)
            fp_log_output = (
                'aaa111|aaa111a|Author 1|First commit|abc123\n'
                'bbb222|bbb222b|Author 2|Merge branch|aaa111 ccc333\n'
                'ddd444|ddd444d|Author 3|After merge|bbb222\n'
            )
            # Full log (to get all commits up to the merge)
            full_log_output = (
                'aaa111|aaa111a|Author 1|First commit|abc123\n'
                'bbb222|bbb222b|Author 2|Merge branch|aaa111 ccc333\n'
            )

            def mock_git(pipe_list):
                cmd = pipe_list[0] if pipe_list else []
                if '--first-parent' in cmd and '--merges' in cmd:
                    # detect_sub_merges: no sub-merges
                    return command.CommandResult(stdout='')
                if '--first-parent' in cmd:
                    return command.CommandResult(stdout=fp_log_output)
                if 'rev-parse' in cmd:
                    # detect_sub_merges: return parents
                    return command.CommandResult(stdout='aaa111\nccc333\n')
                return command.CommandResult(stdout=full_log_output)

            command.TEST_RESULT = mock_git

            info, err = control.get_next_commits(dbs, 'us/next')
            self.assertIsNone(err)
            self.assertTrue(info.merge_found)
            self.assertEqual(len(info.commits), 2)
            self.assertEqual(info.commits[0].chash, 'aaa111a')
            self.assertEqual(info.commits[1].chash, 'bbb222b')
            dbs.close()


class TestApply(unittest.TestCase):
    """Tests for apply command."""

    def setUp(self):
        """Set up test fixtures."""
        fd, self.db_path = tempfile.mkstemp(suffix='.db')
        os.close(fd)
        os.unlink(self.db_path)
        self.old_db_fname = control.DB_FNAME
        control.DB_FNAME = self.db_path
        database.Database.instances.clear()

        # The commits here are made up, so do not look at what they change
        patcher = mock.patch.object(control.extern, 'find_unconfigured',
                                    return_value=[])
        patcher.start()
        self.addCleanup(patcher.stop)

    def tearDown(self):
        """Clean up test fixtures."""
        control.DB_FNAME = self.old_db_fname
        if os.path.exists(self.db_path):
            os.unlink(self.db_path)
        database.Database.instances.clear()
        command.TEST_RESULT = None

    def test_apply_source_not_found(self):
        """Test apply with unknown source"""
        with terminal.capture():
            dbs = database.Database(self.db_path)
            dbs.start()
            dbs.close()

        database.Database.instances.clear()

        args = argparse.Namespace(cmd='apply', source='unknown', branch=None,
                                  remote='ci', target='master')
        with terminal.capture() as (_, stderr):
            ret = control.do_pickman(args)
        self.assertEqual(ret, 1)
        self.assertIn("Source 'unknown' not found", stderr.getvalue())

    def test_apply_no_commits(self):
        """Test apply with no new commits"""
        with terminal.capture():
            dbs = database.Database(self.db_path)
            dbs.start()
            dbs.source_set('us/next', 'abc123')
            dbs.commit()
            dbs.close()

        database.Database.instances.clear()
        command.TEST_RESULT = command.CommandResult(stdout='')

        args = argparse.Namespace(cmd='apply', source='us/next', branch=None,
                                  remote='ci', target='master')
        with terminal.capture() as (stdout, _):
            ret = control.do_pickman(args)
        self.assertEqual(ret, 0)
        self.assertIn('No new commits to cherry-pick', stdout.getvalue())

    def test_apply_unresolved_conflict(self):
        """Test that a conflict left by the agent is not pushed as an MR

        If the agent returns while a cherry-pick is still in progress - say
        it was blocked partway through - pickman must not push the branch,
        create an MR or commit the history on top of the conflict.
        """
        with terminal.capture():
            dbs = database.Database(self.db_path)
            dbs.start()
            dbs.source_set('us/master', 'abc123')
            dbs.commit()
            dbs.close()
        database.Database.instances.clear()

        dbs = database.Database(self.db_path)
        dbs.start()
        self.addCleanup(dbs.close)

        commits = [control.CommitInfo('h' * 40, 'hhhhhhh', 'A commit',
                                      'Me <me@example.com>')]
        args = argparse.Namespace(cmd='apply', source='us/master',
                                  branch='cherry-hhhhhhh', remote='ci',
                                  target='master', push=True)

        # The branch --list check must see the branch as existing
        command.TEST_RESULT = command.CommandResult(stdout='cherry-hhhhhhh')

        with mock.patch.object(control, 'build_applied_map', return_value={}), \
             mock.patch.object(agent, 'cherry_pick_commits',
                               return_value=(True, 'log')), \
             mock.patch.object(agent, 'read_signal_file',
                               return_value=(None, None)), \
             mock.patch.object(control, '_has_unresolved_conflict',
                               return_value=True), \
             mock.patch.object(control, '_abort_in_progress') as mock_abort, \
             mock.patch.object(control, 'push_mr') as mock_push:
            with terminal.capture() as (_, stderr):
                ret, success, _ = control.execute_apply(
                    dbs, 'us/master', commits, 'cherry-hhhhhhh', args)

        self.assertEqual(ret, 1)
        self.assertFalse(success)
        mock_abort.assert_called_once()
        mock_push.assert_not_called()
        self.assertIn('unresolved conflicts', stderr.getvalue())


class TestInProgressOps(unittest.TestCase):
    """Tests for detecting and aborting an in-progress git operation"""

    def tearDown(self):
        """Clean up test fixtures"""
        command.TEST_RESULT = None

    def test_conflict_from_in_progress_ref(self):
        """Test that a cherry-pick in progress is detected"""
        def handle(pipe_list=None, **_):
            args = list(pipe_list[0])
            # rev-parse of CHERRY_PICK_HEAD succeeds, meaning it exists
            if 'CHERRY_PICK_HEAD' in args:
                return command.CommandResult(stdout='deadbeef', return_code=0)
            return command.CommandResult(return_code=1)

        command.TEST_RESULT = handle
        with terminal.capture():
            self.assertTrue(control._has_unresolved_conflict())

    def test_conflict_from_unmerged_path(self):
        """Test that an unmerged path is detected with no ref present"""
        def handle(pipe_list=None, **_):
            args = list(pipe_list[0])
            if 'ls-files' in args:
                return command.CommandResult(stdout='100644 abc 1\tfoo.c\n')
            return command.CommandResult(return_code=1)

        command.TEST_RESULT = handle
        with terminal.capture():
            self.assertTrue(control._has_unresolved_conflict())

    def test_no_conflict(self):
        """Test that a clean tree reports no conflict"""
        command.TEST_RESULT = command.CommandResult(stdout='', return_code=1)
        with terminal.capture():
            self.assertFalse(control._has_unresolved_conflict())

    def test_abort_runs_matching_command(self):
        """Test that abort runs the command for the operation in progress"""
        seen = []

        def handle(pipe_list=None, **_):
            args = list(pipe_list[0])
            seen.append(args)
            # Only a merge is in progress
            if 'rev-parse' in args:
                return command.CommandResult(
                    return_code=0 if 'MERGE_HEAD' in args else 1)
            return command.CommandResult()

        command.TEST_RESULT = handle
        with terminal.capture():
            control._abort_in_progress()

        aborts = [a for a in seen if a[:2] == ['git', 'merge']]
        self.assertEqual(aborts, [['git', 'merge', '--abort']])
        # A cherry-pick was not in progress, so it must not be aborted
        self.assertFalse([a for a in seen if a[:2] == ['git', 'cherry-pick']])


class TestMrSubtree(unittest.TestCase):
    """Tests for working out which subtree an MR updates"""

    def _subtree(self, title):
        """Get the subtree update for an MR with the given title"""
        return control.mr_subtree(gitlab.PickmanMr(
            iid=1, title=title, web_url='', source_branch='cherry-abc',
            description=''))

    def test_subtree(self):
        """Test the name and tag of a subtree update"""
        self.assertEqual(('dts', 'v7.2-dts'), self._subtree(
            "[pickman] Subtree merge tag 'v7.2-dts' of dts repo [1] "
            'into dts/upstream'))
        self.assertEqual(('lwip', 'STABLE-2_2_0'), self._subtree(
            "[skipped] [pickman] Subtree merge tag 'STABLE-2_2_0' of "
            'lwip repo [1] into lib/lwip/lwip'))

    def test_not_subtree(self):
        """Test MRs which do not update a known subtree"""
        self.assertIsNone(self._subtree(
            "[pickman] Merge tag 'v2026.10-rc3' into next"))
        self.assertIsNone(self._subtree(
            "[pickman] Subtree merge tag 'v1.0' of foo repo [1] into foo"))


class TestCommitSource(unittest.TestCase):
    """Tests for commit-source command."""

    def setUp(self):
        """Set up test fixtures."""
        fd, self.db_path = tempfile.mkstemp(suffix='.db')
        os.close(fd)
        os.unlink(self.db_path)
        self.old_db_fname = control.DB_FNAME
        control.DB_FNAME = self.db_path
        database.Database.instances.clear()

    def tearDown(self):
        """Clean up test fixtures."""
        control.DB_FNAME = self.old_db_fname
        if os.path.exists(self.db_path):
            os.unlink(self.db_path)
        database.Database.instances.clear()
        command.TEST_RESULT = None

    def test_commit_source_not_found(self):
        """Test commit-source with unknown source."""
        with terminal.capture():
            dbs = database.Database(self.db_path)
            dbs.start()
            dbs.close()

        database.Database.instances.clear()
        command.TEST_RESULT = command.CommandResult(stdout='fullhash123')

        args = argparse.Namespace(cmd='commit-source', source='unknown',
                                  commit='abc123')
        with terminal.capture() as (_, stderr):
            ret = control.do_pickman(args)
        self.assertEqual(ret, 1)
        self.assertIn("Source 'unknown' not found", stderr.getvalue())

    def test_commit_source_success(self):
        """Test commit-source updates database."""
        with terminal.capture():
            dbs = database.Database(self.db_path)
            dbs.start()
            dbs.source_set('us/next', 'oldcommit12345')
            dbs.commit()
            dbs.close()

        database.Database.instances.clear()
        command.TEST_RESULT = command.CommandResult(stdout='newcommit67890')

        args = argparse.Namespace(cmd='commit-source', source='us/next',
                                  commit='abc123')
        with terminal.capture() as (stdout, _):
            ret = control.do_pickman(args)
        self.assertEqual(ret, 0)
        self.assertIn('oldcommit123', stdout.getvalue())
        self.assertIn('newcommit678', stdout.getvalue())


class TestParseUrl(unittest.TestCase):
    """Tests for parse_url function."""

    def test_parse_ssh_url(self):
        """Test parsing SSH URL."""
        host, path = gitlab.parse_url(
            'git@gitlab.com:group/project.git')
        self.assertEqual(host, 'gitlab.com')
        self.assertEqual(path, 'group/project')

    def test_parse_ssh_url_no_git_suffix(self):
        """Test parsing SSH URL without .git suffix."""
        host, path = gitlab.parse_url(
            'git@gitlab.com:group/project')
        self.assertEqual(host, 'gitlab.com')
        self.assertEqual(path, 'group/project')

    def test_parse_ssh_url_nested_group(self):
        """Test parsing SSH URL with nested group."""
        host, path = gitlab.parse_url(
            'git@gitlab.denx.de:u-boot/custodians/u-boot-dm.git')
        self.assertEqual(host, 'gitlab.denx.de')
        self.assertEqual(path, 'u-boot/custodians/u-boot-dm')

    def test_parse_https_url(self):
        """Test parsing HTTPS URL."""
        host, path = gitlab.parse_url(
            'https://gitlab.com/group/project.git')
        self.assertEqual(host, 'gitlab.com')
        self.assertEqual(path, 'group/project')

    def test_parse_https_url_no_git_suffix(self):
        """Test parsing HTTPS URL without .git suffix."""
        host, path = gitlab.parse_url(
            'https://gitlab.com/group/project')
        self.assertEqual(host, 'gitlab.com')
        self.assertEqual(path, 'group/project')

    def test_parse_http_url(self):
        """Test parsing HTTP URL."""
        host, path = gitlab.parse_url(
            'http://gitlab.example.com/group/project.git')
        self.assertEqual(host, 'gitlab.example.com')
        self.assertEqual(path, 'group/project')

    def test_parse_invalid_url(self):
        """Test parsing invalid URL."""
        host, path = gitlab.parse_url('not-a-valid-url')
        self.assertIsNone(host)
        self.assertIsNone(path)

    def test_parse_empty_url(self):
        """Test parsing empty URL."""
        host, path = gitlab.parse_url('')
        self.assertIsNone(host)
        self.assertIsNone(path)


class TestCheckAvailable(unittest.TestCase):
    """Tests for GitLab availability checks."""

    def test_check_available_false(self):
        """Test check_available returns False when gitlab not installed."""
        with mock.patch.object(gitlab, 'AVAILABLE', False):
            with terminal.capture():
                result = gitlab.check_available()
            self.assertFalse(result)

    def test_check_available_true(self):
        """Test check_available returns True when gitlab is installed."""
        with mock.patch.object(gitlab, 'AVAILABLE', True):
            with terminal.capture():
                result = gitlab.check_available()
            self.assertTrue(result)


class TestGetPushUrl(unittest.TestCase):
    """Tests for get_push_url function."""

    def test_get_push_url_success(self):
        """Test successful push URL generation."""
        with mock.patch.object(gitlab, 'get_token',
                               return_value='test-token'):
            with mock.patch.object(
                    gitlab, 'get_remote_url',
                    return_value=TEST_SSH_URL):
                url = gitlab.get_push_url('origin')
        self.assertEqual(url, TEST_OAUTH_URL)

    def test_get_push_url_no_token(self):
        """Test returns None when no token available."""
        with mock.patch.object(gitlab, 'get_token', return_value=None):
            url = gitlab.get_push_url('origin')
        self.assertIsNone(url)

    def test_get_push_url_invalid_remote(self):
        """Test returns None for invalid remote URL."""
        with mock.patch.object(gitlab, 'get_token',
                               return_value='test-token'):
            with mock.patch.object(gitlab, 'get_remote_url',
                                   return_value='not-a-valid-url'):
                url = gitlab.get_push_url('origin')
        self.assertIsNone(url)

    def test_get_push_url_https_remote(self):
        """Test with HTTPS remote URL."""
        with mock.patch.object(gitlab, 'get_token',
                               return_value='test-token'):
            with mock.patch.object(gitlab, 'get_remote_url',
                                   return_value=TEST_HTTPS_URL):
                url = gitlab.get_push_url('origin')
        self.assertEqual(url, TEST_OAUTH_URL)


class TestPushBranch(unittest.TestCase):
    """Tests for push_branch function."""

    def setUp(self):
        """Pretend that HEAD holds the work for the branch being pushed"""
        patcher = mock.patch.object(gitlab, 'check_push_head',
                                    return_value=None)
        patcher.start()
        self.addCleanup(patcher.stop)

    def test_push_branch_force_with_remote_ref(self):
        """Test force push when remote branch exists uses --force-with-lease."""
        with mock.patch.object(gitlab, 'get_push_url',
                               return_value=TEST_SHORT_OAUTH_URL):
            with mock.patch.object(command, 'output') as mock_output:
                mock_output.side_effect = [
                    None,  # fetch succeeds
                    'abc123def\n',  # rev-parse returns OID
                    None,  # push succeeds
                ]
                result = gitlab.push_branch('ci', 'test-branch', force=True)

        self.assertTrue(result)
        # Should fetch, rev-parse, then push with --force-with-lease
        calls = mock_output.call_args_list
        self.assertEqual(len(calls), 3)
        self.assertEqual(calls[0], mock.call(
            'git', 'fetch', 'ci',
            '+refs/heads/test-branch:refs/remotes/ci/test-branch'))
        self.assertEqual(calls[1], mock.call(
            'git', 'rev-parse', 'refs/remotes/ci/test-branch'))
        push_args = calls[2][0]
        self.assertIn('--force-with-lease=test-branch:abc123def',
                      push_args)

    def test_push_branch_force_no_remote_ref(self):
        """Test force push when remote branch doesn't exist uses --force."""
        with mock.patch.object(gitlab, 'get_push_url',
                               return_value=TEST_SHORT_OAUTH_URL):
            with mock.patch.object(command, 'output') as mock_output:
                # Fetch fails (branch doesn't exist on remote)
                mock_output.side_effect = [
                    command.CommandExc('fetch failed',
                                       command.CommandResult()),  # fetch fails
                    None,  # push succeeds
                ]
                result = gitlab.push_branch('ci', 'new-branch', force=True)

        self.assertTrue(result)
        # Should try fetch, fail, then push with --force
        # (not --force-with-lease)
        calls = mock_output.call_args_list
        self.assertEqual(len(calls), 2)
        push_args = calls[1][0]
        self.assertIn('--force', push_args)
        self.assertNotIn('--force-with-lease', ' '.join(push_args))

    def test_push_branch_no_force(self):
        """Test regular push without force doesn't fetch or use force flags."""
        with mock.patch.object(gitlab, 'get_push_url',
                               return_value=TEST_SHORT_OAUTH_URL):
            with mock.patch.object(command, 'output') as mock_output:
                result = gitlab.push_branch('ci', 'test-branch', force=False)

        self.assertTrue(result)
        # Should only push, no fetch, no force flags
        calls = mock_output.call_args_list
        self.assertEqual(len(calls), 1)
        push_args = calls[0][0]
        self.assertNotIn('--force', ' '.join(push_args))
        self.assertNotIn('fetch', ' '.join(push_args))

    def test_push_branch_tracking(self):
        """Test that only a push to a named remote sets the upstream"""
        with mock.patch.object(gitlab, 'get_push_url',
                               return_value=TEST_SHORT_OAUTH_URL):
            with mock.patch.object(command, 'output') as mock_output:
                gitlab.push_branch('ci', 'test-branch')
        push_args = mock_output.call_args_list[0][0]
        self.assertIn(TEST_SHORT_OAUTH_URL, push_args)
        self.assertNotIn('-u', push_args)

        with mock.patch.object(gitlab, 'get_push_url', return_value=None):
            with mock.patch.object(command, 'output') as mock_output:
                gitlab.push_branch('ci', 'test-branch')
        push_args = mock_output.call_args_list[0][0]
        self.assertIn('ci', push_args)
        self.assertIn('-u', push_args)


class TestCheckPushHead(unittest.TestCase):
    """Tests for checking that HEAD can be pushed to a branch"""

    def setUp(self):
        """Create a repo with a commit, on the branch 'cherry-abc'"""
        self.test_dir = tempfile.mkdtemp()
        self.orig_dir = os.getcwd()
        _git_init(self.test_dir)
        _git(self.test_dir, 'commit', '-q', '--allow-empty', '-m', 'first')
        _git(self.test_dir, 'checkout', '-q', '-b', 'cherry-abc')
        os.chdir(self.test_dir)

    def tearDown(self):
        """Remove the repo"""
        os.chdir(self.orig_dir)
        shutil.rmtree(self.test_dir)

    def test_check(self):
        """Test the branches which HEAD may be on"""
        self.assertIsNone(gitlab.check_push_head('cherry-abc'))
        _git(self.test_dir, 'checkout', '-q', '-b', 'cherry-abc-v2')
        self.assertIsNone(gitlab.check_push_head('cherry-abc'))

        # Another MR's branch, including one whose name starts the same way
        self.assertEqual("HEAD is on 'cherry-abc-v2'",
                         gitlab.check_push_head('cherry-ab'))
        self.assertEqual("HEAD is on 'cherry-abc-v2'",
                         gitlab.check_push_head('cherry-xyz'))

        _git(self.test_dir, 'checkout', '-q', '--detach')
        self.assertIn('detached', gitlab.check_push_head('cherry-abc'))

    def test_push_refused(self):
        """Test that push_branch() refuses to push the wrong HEAD"""
        with mock.patch.object(gitlab, 'get_push_url') as push_url, \
             terminal.capture() as (_, stderr):
            with self.assertRaises(command.CommandExc):
                gitlab.push_branch('ci', 'cherry-xyz', force=True)
        push_url.assert_not_called()
        self.assertIn("Refusing to push to 'cherry-xyz': HEAD is on "
                      "'cherry-abc'", stderr.getvalue())


class TestConfigFile(unittest.TestCase):
    """Tests for config file support."""

    def setUp(self):
        """Set up test fixtures."""
        self.config_dir = tempfile.mkdtemp()
        self.config_file = os.path.join(self.config_dir, 'pickman.conf')

    def tearDown(self):
        """Clean up test fixtures."""
        shutil.rmtree(self.config_dir)

    def test_get_token_from_config(self):
        """Test getting token from config file."""
        tools.write_file(self.config_file,
                         '[gitlab]\ntoken = test-config-token\n',
                         binary=False)

        with mock.patch.object(gitlab, 'CONFIG_FILE', self.config_file):
            token = gitlab.get_token()
        self.assertEqual(token, 'test-config-token')

    def test_get_token_fallback_to_env(self):
        """Test falling back to environment variable."""
        # Config file doesn't exist
        with mock.patch.object(gitlab, 'CONFIG_FILE', '/nonexistent/path'):
            with mock.patch.dict(os.environ, {'GITLAB_TOKEN': 'env-token'}):
                token = gitlab.get_token()
        self.assertEqual(token, 'env-token')

    def test_get_token_config_missing_section(self):
        """Test config file without gitlab section."""
        tools.write_file(self.config_file, '[other]\nkey = value\n',
                         binary=False)

        with mock.patch.object(gitlab, 'CONFIG_FILE', self.config_file):
            with mock.patch.dict(os.environ, {'GITLAB_TOKEN': 'env-token'}):
                token = gitlab.get_token()
        self.assertEqual(token, 'env-token')

    def test_get_config_value(self):
        """Test get_config_value function."""
        tools.write_file(self.config_file, '[section1]\nkey1 = value1\n',
                         binary=False)

        with mock.patch.object(gitlab, 'CONFIG_FILE', self.config_file):
            value = gitlab.get_config_value('section1', 'key1')
        self.assertEqual(value, 'value1')

    def test_config_hidden_in_tests(self):
        """Test that the tests do not see the user's config file"""
        self.assertEqual(gitlab.CONFIG_FILE, '/nonexistent/pickman.conf')

    def test_import_keeps_config(self):
        """Test that a pickman command still reads the user's config file

        Every command imports the tests, so this needs a fresh interpreter
        """
        tools_dir = os.path.dirname(os.path.dirname(gitlab.__file__))
        env = dict(os.environ, HOME=self.config_dir, PYTHONPATH=tools_dir)
        out = subprocess.run(
            [sys.executable, '-c',
             'from pickman import __main__, gitlab_api; '
             'print(gitlab_api.CONFIG_FILE)'],
            capture_output=True, text=True, check=True, env=env).stdout
        self.assertEqual(out.strip(),
                         os.path.join(self.config_dir, '.config',
                                      'pickman.conf'))


class TestCheckPermissions(unittest.TestCase):
    """Tests for check_permissions function."""

    @mock.patch.object(gitlab, 'get_remote_url')
    @mock.patch.object(gitlab, 'get_token')
    @mock.patch.object(gitlab, 'AVAILABLE', True)
    def test_check_permissions_developer(self, mock_token, mock_url):
        """Test checking permissions for a developer."""
        mock_token.return_value = 'test-token'
        mock_url.return_value = 'git@gitlab.com:group/project.git'

        mock_user = mock.MagicMock()
        mock_user.username = 'testuser'
        mock_user.id = 123

        mock_member = mock.MagicMock()
        mock_member.access_level = 30  # Developer

        mock_project = mock.MagicMock()
        mock_project.members.get.return_value = mock_member

        mock_glab = mock.MagicMock()
        mock_glab.user = mock_user
        mock_glab.projects.get.return_value = mock_project

        with mock.patch('gitlab.Gitlab', return_value=mock_glab):
            perms = gitlab.check_permissions('origin')

        self.assertIsNotNone(perms)
        self.assertEqual(perms.user, 'testuser')
        self.assertEqual(perms.access_level, 30)
        self.assertEqual(perms.access_name, 'Developer')
        self.assertTrue(perms.can_push)
        self.assertTrue(perms.can_create_mr)
        self.assertFalse(perms.can_merge)

    @mock.patch.object(gitlab, 'AVAILABLE', False)
    def test_check_permissions_not_available(self):
        """Test check_permissions when gitlab not available."""
        with terminal.capture():
            perms = gitlab.check_permissions('origin')
        self.assertIsNone(perms)

    @mock.patch.object(gitlab, 'get_token')
    @mock.patch.object(gitlab, 'AVAILABLE', True)
    def test_check_permissions_no_token(self, mock_token):
        """Test check_permissions when no token set."""
        mock_token.return_value = None
        with terminal.capture():
            perms = gitlab.check_permissions('origin')
        self.assertIsNone(perms)


class TestUpdateMrDescription(unittest.TestCase):
    """Tests for update_mr_desc function."""

    @mock.patch.object(gitlab, 'get_remote_url')
    @mock.patch.object(gitlab, 'get_token')
    @mock.patch.object(gitlab, 'AVAILABLE', True)
    def test_update_mr_desc_success(self, mock_token, mock_url):
        """Test successful MR description update."""
        mock_token.return_value = 'test-token'
        mock_url.return_value = 'git@gitlab.com:group/project.git'

        mock_mr = mock.MagicMock()
        mock_project = mock.MagicMock()
        mock_project.mergerequests.get.return_value = mock_mr

        with mock.patch('gitlab.Gitlab') as mock_gitlab:
            mock_gitlab.return_value.projects.get.return_value = mock_project

            result = gitlab.update_mr_desc('origin', 123,
                                                      'New description')

            self.assertTrue(result)
            self.assertEqual(mock_mr.description, 'New description')
            mock_mr.save.assert_called_once()

    @mock.patch.object(gitlab, 'AVAILABLE', False)
    def test_update_mr_desc_not_available(self):
        """Test update_mr_desc when gitlab not available."""
        with terminal.capture():
            result = gitlab.update_mr_desc('origin', 123, 'desc')
        self.assertFalse(result)

    @mock.patch.object(gitlab, 'get_token')
    @mock.patch.object(gitlab, 'AVAILABLE', True)
    def test_update_mr_desc_no_token(self, mock_token):
        """Test update_mr_desc when no token set."""
        mock_token.return_value = None
        with terminal.capture():
            result = gitlab.update_mr_desc('origin', 123, 'desc')
        self.assertFalse(result)


class TestGetPickmanMrs(unittest.TestCase):
    """Tests for get_pickman_mrs function."""

    @mock.patch.object(gitlab, 'get_remote_url')
    @mock.patch.object(gitlab, 'get_token')
    @mock.patch.object(gitlab, 'AVAILABLE', True)
    def test_get_pickman_mrs_sorted_oldest_first(self, mock_token, mock_url):
        """Test that MRs are requested sorted by created_at ascending."""
        mock_token.return_value = 'test-token'
        mock_url.return_value = 'git@gitlab.com:group/project.git'

        # Create mock MRs with [pickman] in the title
        mock_mr1 = mock.MagicMock()
        mock_mr1.iid = 1
        mock_mr1.title = '[pickman] Older MR'
        mock_mr1.web_url = TEST_MR_1_URL
        mock_mr1.source_branch = 'cherry-1'
        mock_mr1.description = 'desc1'
        mock_mr1.has_conflicts = False
        mock_mr1.detailed_merge_status = 'mergeable'
        mock_mr1.diverged_commits_count = 0
        mock_mr1.sha = 'abc123'

        mock_mr2 = mock.MagicMock()
        mock_mr2.iid = 2
        mock_mr2.title = '[pickman] Newer MR'
        mock_mr2.web_url = 'https://gitlab.com/mr/2'
        mock_mr2.source_branch = 'cherry-2'
        mock_mr2.description = 'desc2'
        mock_mr2.has_conflicts = False
        mock_mr2.detailed_merge_status = 'mergeable'
        mock_mr2.diverged_commits_count = 0

        mock_project = mock.MagicMock()
        # Return MRs in the order they would come from GitLab (oldest first)
        mock_project.mergerequests.list.return_value = [mock_mr1, mock_mr2]
        mock_project.mergerequests.get.side_effect = [mock_mr1, mock_mr2]

        with mock.patch('gitlab.Gitlab') as mock_gitlab:
            mock_gitlab.return_value.projects.get.return_value = mock_project

            result = gitlab.get_pickman_mrs('origin', state='opened')

        # Verify the list call includes sorting parameters
        mock_project.mergerequests.list.assert_called_once_with(
            state='opened', order_by='created_at', sort='asc', get_all=True)

        # Verify we got both MRs in order
        self.assertEqual(len(result), 2)
        self.assertEqual(result[0].iid, 1)
        self.assertEqual(result[1].iid, 2)
        self.assertEqual('abc123', result[0].sha)


class TestCreateMr(unittest.TestCase):
    """Tests for create_mr function."""

    @mock.patch.object(gitlab, 'get_token')
    @mock.patch.object(gitlab, 'AVAILABLE', True)
    def test_create_mr_409_returns_existing(self, mock_token):
        """Test that 409 error returns existing MR URL."""
        tout.init(tout.INFO)
        mock_token.return_value = 'test-token'

        # Create mock existing MR
        mock_existing_mr = mock.MagicMock()
        mock_existing_mr.web_url = TEST_MR_URL

        mock_project = mock.MagicMock()
        mock_project.mergerequests.list.return_value = [mock_existing_mr]

        # Simulate 409 Conflict error
        mock_project.mergerequests.create.side_effect = \
            gitlab.MrCreateError(response_code=409)

        with mock.patch('gitlab.Gitlab') as mock_gitlab:
            mock_gitlab.return_value.projects.get.return_value = mock_project

            with terminal.capture():
                result = gitlab.create_mr(
                    'gitlab.com', 'group/project',
                    'cherry-abc', 'master', 'Test MR')

        self.assertEqual(result, mock_existing_mr.web_url)
        mock_project.mergerequests.list.assert_called_once_with(
            source_branch='cherry-abc', state='opened')

    @mock.patch.object(gitlab, 'get_token')
    @mock.patch.object(gitlab, 'AVAILABLE', True)
    @mock.patch('time.sleep')
    def test_create_mr_retries_missing_branch(self, mock_sleep, mock_token):
        """Test that a missing source branch is retried until GitLab sees it"""
        tout.init(tout.INFO)
        mock_token.return_value = 'test-token'
        mock_mr = mock.MagicMock()
        mock_mr.web_url = TEST_MR_URL
        missing = gitlab.MrCreateError(
            response_code=400,
            message="400: {'source_branch': ['does not exist']}")
        mock_project = mock.MagicMock()
        mock_project.mergerequests.create.side_effect = [missing, missing,
                                                         mock_mr]

        with mock.patch('gitlab.Gitlab') as mock_gitlab:
            mock_gitlab.return_value.projects.get.return_value = mock_project
            with terminal.capture():
                result = gitlab.create_mr(
                    'gitlab.com', 'group/project',
                    'cherry-abc', 'master', 'Test MR')

        self.assertEqual(TEST_MR_URL, result)
        self.assertEqual(3, mock_project.mergerequests.create.call_count)
        self.assertEqual([mock.call(1), mock.call(2)],
                         mock_sleep.call_args_list)

    @mock.patch.object(gitlab, 'get_token')
    @mock.patch.object(gitlab, 'AVAILABLE', True)
    @mock.patch('time.sleep')
    def test_create_mr_missing_branch_gives_up(self, mock_sleep, mock_token):
        """Test that create_mr() gives up if the branch never appears"""
        tout.init(tout.INFO)
        mock_token.return_value = 'test-token'
        mock_project = mock.MagicMock()
        mock_project.mergerequests.create.side_effect = gitlab.MrCreateError(
            response_code=400,
            message="400: {'source_branch': ['does not exist']}")

        with mock.patch('gitlab.Gitlab') as mock_gitlab:
            mock_gitlab.return_value.projects.get.return_value = mock_project
            with terminal.capture() as (_, err):
                result = gitlab.create_mr(
                    'gitlab.com', 'group/project',
                    'cherry-abc', 'master', 'Test MR')

        self.assertIsNone(result)
        self.assertEqual(len(gitlab.MR_RETRY_DELAYS) + 1,
                         mock_project.mergerequests.create.call_count)
        self.assertEqual(len(gitlab.MR_RETRY_DELAYS), mock_sleep.call_count)
        self.assertIn('does not exist', err.getvalue())

    @mock.patch.object(gitlab, 'get_token')
    @mock.patch.object(gitlab, 'AVAILABLE', True)
    @mock.patch('time.sleep')
    def test_create_mr_other_error_no_retry(self, mock_sleep, mock_token):
        """Test that other errors are reported without retrying"""
        tout.init(tout.INFO)
        mock_token.return_value = 'test-token'
        mock_project = mock.MagicMock()
        mock_project.mergerequests.create.side_effect = gitlab.MrCreateError(
            response_code=400, message="400: {'title': [\"can't be blank\"]}")

        with mock.patch('gitlab.Gitlab') as mock_gitlab:
            mock_gitlab.return_value.projects.get.return_value = mock_project
            with terminal.capture():
                result = gitlab.create_mr(
                    'gitlab.com', 'group/project',
                    'cherry-abc', 'master', '')

        self.assertIsNone(result)
        mock_project.mergerequests.create.assert_called_once()
        mock_sleep.assert_not_called()

    def _fail(self, exc):
        """Try to create a merge request, with GitLab raising an error

        Returns:
            tuple: URL returned, stderr output
        """
        mock_project = mock.MagicMock()
        mock_project.mergerequests.create.side_effect = exc
        with mock.patch.object(gitlab, 'get_token', return_value='tok123'), \
                mock.patch.object(gitlab, 'AVAILABLE', True), \
                mock.patch('gitlab.Gitlab') as mock_gitlab, \
                terminal.capture() as (_, stderr):
            mock_gitlab.return_value.projects.get.return_value = mock_project
            url = gitlab.create_mr('gitlab.com', 'group/project',
                                   'cherry-abc', 'master', 'Test MR')
        return url, stderr.getvalue()

    def test_create_mr_error_reply(self):
        """Test that a failure shows GitLab's status and reply"""
        url, err = self._fail(gitlab.MrCreateError(
            500, 'Failed to create object',
            b'{"message": "boom for tok123"}'))
        self.assertIsNone(url)
        self.assertIn('GitLab API error: HTTP 500: Failed to create object; '
                      'reply: {"message": "boom for <token>"}', err)
        self.assertNotIn('tok123', err)

        # Any other GitLab error is shown the same way
        url, err = self._fail(gitlab.gitlab.exceptions.GitlabHttpError(
            'Bad Gateway', 502, 'see https://user:tok@host/x'))
        self.assertIsNone(url)
        self.assertIn('GitLab API error: HTTP 502: Bad Gateway; reply: see '
                      'https://<auth>@host/x', err)

    def test_describe_error(self):
        """Test describing GitLab errors which have little to say"""
        self.assertEqual('oops', gitlab.describe_error(Exception('oops'),
                                                       None))
        exc = gitlab.MrCreateError(400, 'Bad', b'x' * 2000)
        reply = 'x' * gitlab.ERROR_REPLY_MAX
        self.assertEqual(f'HTTP 400: Bad; reply: {reply}',
                         gitlab.describe_error(exc, 'tok'))


class TestPushAndCreateMr(unittest.TestCase):
    """Tests for push_and_create_mr()"""

    def _run(self, results):
        """Push a branch, with create_mr() giving each of some results

        Returns:
            tuple: URL returned, mock for create_mr(), mock for sleep(),
                stderr output
        """
        with mock.patch.object(gitlab, 'get_remote_url',
                               return_value='git@gitlab.com:group/proj.git'), \
                mock.patch.object(gitlab, 'push_branch') as push, \
                mock.patch.object(gitlab, 'create_mr',
                                  side_effect=results) as create, \
                mock.patch.object(gitlab, 'ensure_mr_pipeline'), \
                mock.patch('time.sleep') as sleep, \
                terminal.capture() as (_, stderr):
            url = gitlab.push_and_create_mr('ci', 'cherry-abc', 'master',
                                            'Title')
        push.assert_called_once_with('ci', 'cherry-abc', force=True)
        return url, create, sleep, stderr.getvalue()

    def test_retry(self):
        """Test trying again to create a merge request for a pushed branch"""
        url, create, sleep, err = self._run([None, TEST_MR_URL])
        self.assertEqual(TEST_MR_URL, url)
        self.assertEqual(2, create.call_count)
        sleep.assert_called_once_with(gitlab.MR_RETRY_SECS)
        self.assertIn('Cannot create the merge request, so trying again in '
                      f'{gitlab.MR_RETRY_SECS} seconds', err)

    def test_give_up(self):
        """Test giving up on a merge request after a few tries"""
        url, create, sleep, _ = self._run([None] * gitlab.MR_TRIES)
        self.assertIsNone(url)
        self.assertEqual(gitlab.MR_TRIES, create.call_count)
        self.assertEqual(gitlab.MR_TRIES - 1, sleep.call_count)

    def test_first_time(self):
        """Test that a merge request created at once needs no wait"""
        url, create, sleep, err = self._run([TEST_MR_URL])
        self.assertEqual(TEST_MR_URL, url)
        self.assertEqual(1, create.call_count)
        sleep.assert_not_called()
        self.assertEqual('', err)


class TestGetMrApprovers(unittest.TestCase):
    """Tests for get_mr_approvers()"""

    def test_approvers(self):
        """Test reading who has approved a merge request"""
        project = mock.MagicMock()
        merge_req = project.mergerequests.get.return_value
        merge_req.approvals.get.return_value.approved_by = [
            {'user': {'username': 'sjg', 'id': 1}}]
        with mock.patch.object(gitlab, 'get_project', return_value=project):
            self.assertEqual(['sjg'], gitlab.get_mr_approvers('ci', 100))
        project.mergerequests.get.assert_called_once_with(100, lazy=True)

        # No project, e.g. with no token, or an error, gives None
        with mock.patch.object(gitlab, 'get_project', return_value=None):
            self.assertIsNone(gitlab.get_mr_approvers('ci', 100))
        merge_req.approvals.get.side_effect = (
            gitlab.gitlab.exceptions.GitlabGetError('Not found', 404))
        with mock.patch.object(gitlab, 'get_project', return_value=project), \
                terminal.capture() as (_, stderr):
            self.assertIsNone(gitlab.get_mr_approvers('ci', 100))
        self.assertIn('GitLab API error: 404: Not found', stderr.getvalue())


class TestParseApplyWithPush(unittest.TestCase):
    """Tests for apply command with push options."""

    def test_parse_apply_with_push(self):
        """Test parsing apply command with push option."""
        args = pickman.parse_args(['apply', 'us/next', '-p'])
        self.assertEqual(args.cmd, 'apply')
        self.assertEqual(args.source, 'us/next')
        self.assertTrue(args.push)
        self.assertEqual(args.remote, 'ci')
        self.assertEqual(args.target, 'master')

    def test_parse_apply_with_push_options(self):
        """Test parsing apply command with all push options."""
        args = pickman.parse_args([
            'apply', 'us/next', '-p',
            '-r', 'origin', '-t', 'main'
        ])
        self.assertEqual(args.cmd, 'apply')
        self.assertTrue(args.push)
        self.assertEqual(args.remote, 'origin')
        self.assertEqual(args.target, 'main')


class TestParseStep(unittest.TestCase):
    """Tests for step command argument parsing."""

    def test_parse_step_defaults(self):
        """Test parsing step command with defaults."""
        args = pickman.parse_args(['step', 'us/next'])
        self.assertEqual(args.cmd, 'step')
        self.assertEqual(args.source, 'us/next')
        self.assertEqual(args.max_mrs, 5)
        self.assertEqual(args.remote, 'ci')
        self.assertEqual(args.target, 'master')

    def test_parse_step_with_options(self):
        """Test parsing step command with all options."""
        args = pickman.parse_args(['step', 'us/next', '-m', '3',
                                   '-r', 'origin', '-t', 'main'])
        self.assertEqual(args.cmd, 'step')
        self.assertEqual(args.source, 'us/next')
        self.assertEqual(args.max_mrs, 3)
        self.assertEqual(args.remote, 'origin')
        self.assertEqual(args.target, 'main')


class TestParseMrDescription(unittest.TestCase):
    """Tests for parse_mr_description function."""

    def test_parse_mr_description(self):
        """Test parsing a valid MR description."""
        description = """## 2025-01-15: us/next

Branch: cherry-abc123

Commits:
- abc123a First commit
- def456b Second commit
- caf789c Third commit

### Conversation log
Some log text"""
        source, last_hash = control.parse_mr_description(description)
        self.assertEqual(source, 'us/next')
        self.assertEqual(last_hash, 'caf789c')

    def test_parse_mr_description_single_commit(self):
        """Test parsing MR description with single commit."""
        description = """## 2025-01-15: feature/branch

Branch: cherry-xyz

Commits:
- abc1234 Only commit"""
        source, last_hash = control.parse_mr_description(description)
        self.assertEqual(source, 'feature/branch')
        self.assertEqual(last_hash, 'abc1234')

    def test_parse_mr_description_invalid(self):
        """Test parsing invalid MR description."""
        source, last_hash = control.parse_mr_description('invalid description')
        self.assertIsNone(source)
        self.assertIsNone(last_hash)

    def test_parse_mr_description_no_commits(self):
        """Test parsing MR description without commits."""
        description = """## 2025-01-15: us/next

Branch: cherry-abc"""
        source, last_hash = control.parse_mr_description(description)
        self.assertIsNone(source)
        self.assertIsNone(last_hash)

    def test_parse_mr_description_ignores_chashes(self):
        """Test that short numbers in conversation log are not matched."""
        description = """## 2025-01-15: us/next

Branch: cherry-abc123

Commits:
- abc123a First commit
- def456b Second commit

### Conversation log
- 1 board built (sandbox)
- 2 tests passed"""
        source, last_hash = control.parse_mr_description(description)
        self.assertEqual(source, 'us/next')
        # Should match def456b, not "1" or "2" from conversation log
        self.assertEqual(last_hash, 'def456b')


class TestStep(unittest.TestCase):
    """Tests for step command."""

    def test_step_with_pending_mr(self):
        """Test step does nothing when MR is pending."""
        mock_mr = gitlab.PickmanMr(
            iid=123,
            title='[pickman] Test MR',
            web_url='https://gitlab.com/mr/123',
            source_branch='cherry-test',
            description='Test',
        )
        mock_info = control.NextCommitsInfo(
            commits=['fake'], merge_found=True, advance_to='abc123')
        with mock.patch.object(control, 'run_git'):
            with mock.patch.object(gitlab, 'get_merged_pickman_mrs',
                                   return_value=[]):
                with mock.patch.object(gitlab, 'get_open_pickman_mrs',
                                       return_value=[mock_mr]):
                    with mock.patch.object(
                            control, '_prepare_get_commits',
                            return_value=(mock_info, None)):
                        args = argparse.Namespace(
                            cmd='step', source='us/next', remote='ci',
                            target='master', max_mrs=1, fix_retries=3)
                        with terminal.capture():
                            ret = control.do_step(args, None)

        self.assertEqual(ret, 0)

    def test_fetch_source(self):
        """Test fetching the remote which a source comes from"""
        def git(args):
            if args == ['remote']:
                return 'ci\nus'
            return ''

        with mock.patch.object(control, 'run_git',
                               side_effect=git) as mock_git:
            with terminal.capture():
                self.assertTrue(control.fetch_source('us/main'))
        mock_git.assert_called_with(['fetch', 'us'])

        # A local branch, or one from an unknown remote, is not fetched
        with mock.patch.object(control, 'run_git',
                               side_effect=git) as mock_git:
            self.assertFalse(control.fetch_source('main'))
            self.assertFalse(control.fetch_source('other/main'))
        mock_git.assert_called_once_with(['remote'])

    def test_fetch_source_fails(self):
        """Test that a failed fetch is reported but does not stop a step"""
        def git(args):
            if args == ['remote']:
                return 'us'
            raise command.CommandExc('no network', None)

        with mock.patch.object(control, 'run_git', side_effect=git):
            with terminal.capture() as (_, err):
                self.assertFalse(control.fetch_source('us/main'))
        self.assertIn('Failed to fetch us: no network', err.getvalue())

    def test_step_fetches_source(self):
        """Test that step fetches the source before looking for commits"""
        calls = []
        with mock.patch.object(gitlab, 'get_merged_pickman_mrs',
                               return_value=[]):
            with mock.patch.object(gitlab, 'get_open_pickman_mrs',
                                   return_value=[]):
                with mock.patch.object(
                        control, 'fetch_source',
                        side_effect=lambda src: calls.append(('fetch', src))):
                    with mock.patch.object(
                            control, '_prepare_get_commits',
                            side_effect=lambda *a: calls.append(
                                ('prepare', a[1])) or (None, 0)):
                        args = argparse.Namespace(
                            cmd='step', source='us/next', remote='ci',
                            target='master', max_mrs=1, fix_retries=3)
                        with terminal.capture():
                            ret = control.do_step(args, None)

        self.assertEqual(ret, 0)
        self.assertEqual(calls, [('fetch', 'us/next'), ('prepare', 'us/next')])

    def test_step_tip(self):
        """Test that step stops at the tip which the poll chooses"""
        with mock.patch.object(gitlab, 'get_merged_pickman_mrs',
                               return_value=[]), \
                mock.patch.object(gitlab, 'get_open_pickman_mrs',
                                  return_value=[]), \
                mock.patch.object(control, 'fetch_source'), \
                mock.patch.object(control, '_prepare_get_commits',
                                  return_value=(None, 0)) as prepare:
            args = argparse.Namespace(
                cmd='step', source='us/main', remote='ci', target='master',
                max_mrs=1, fix_retries=3, tip='v2027.01-rc2')
            with terminal.capture():
                self.assertEqual(0, control.do_step(args, None))
        prepare.assert_called_once_with(None, 'us/main', 'ci', 'master',
                                        'v2027.01-rc2')

    def test_step_gitlab_error(self):
        """Test step when GitLab API returns error."""
        with mock.patch.object(gitlab, 'get_merged_pickman_mrs',
                               return_value=None):
            args = argparse.Namespace(cmd='step', source='us/next',
                                      remote='ci', target='master',
                                      max_mrs=5)
            with terminal.capture():
                ret = control.do_step(args, None)

        self.assertEqual(ret, 1)

    def test_step_timeout(self):
        """Test step when GitLab stops answering"""
        with mock.patch.object(gitlab, 'get_merged_pickman_mrs',
                               side_effect=requests.exceptions.ReadTimeout(
                                   'Read timed out')):
            args = argparse.Namespace(cmd='step', source='us/next',
                                      remote='ci', target='master',
                                      max_mrs=5)
            with terminal.capture() as (_, err):
                ret = control.do_step(args, None)

        self.assertEqual(ret, 1)
        self.assertIn('step failed with connection error: Read timed out',
                      err.getvalue())

    def test_step_open_mrs_error(self):
        """Test step when get_open_pickman_mrs returns error."""
        with mock.patch.object(gitlab, 'get_merged_pickman_mrs',
                               return_value=[]):
            with mock.patch.object(gitlab, 'get_open_pickman_mrs',
                                   return_value=None):
                args = argparse.Namespace(cmd='step', source='us/next',
                                          remote='ci', target='master',
                                          max_mrs=5)
                with terminal.capture():
                    ret = control.do_step(args, None)

        self.assertEqual(ret, 1)

    def test_step_allows_below_max(self):
        """Test step allows new MR when count is below max_mrs."""
        mock_mr = gitlab.PickmanMr(
            iid=123,
            title='[pickman] Test MR',
            web_url='https://gitlab.com/mr/123',
            source_branch='cherry-test',
            description='Test',
        )
        mock_info = control.NextCommitsInfo(
            commits=['fake'], merge_found=True, advance_to='abc123')
        with mock.patch.object(control, 'run_git'):
            with mock.patch.object(gitlab, 'get_merged_pickman_mrs',
                                   return_value=[]):
                with mock.patch.object(gitlab, 'get_open_pickman_mrs',
                                       return_value=[mock_mr]):
                    with mock.patch.object(
                            control, '_prepare_get_commits',
                            return_value=(mock_info, None)):
                        with mock.patch.object(control, 'do_apply',
                                               return_value=0) as mock_apply:
                            args = argparse.Namespace(
                                cmd='step', source='us/next', remote='ci',
                                target='master', max_mrs=5, fix_retries=3)
                            with terminal.capture():
                                ret = control.do_step(args, None)

        # With 1 open MR and max_mrs=5, it should try to create a new one
        self.assertEqual(ret, 0)
        mock_apply.assert_called_once()

    def test_step_blocks_at_max(self):
        """Test step blocks new MR when at max_mrs limit."""
        mock_mrs = [
            gitlab.PickmanMr(
                iid=i,
                title=f'[pickman] Test MR {i}',
                web_url=f'https://gitlab.com/mr/{i}',
                source_branch=f'cherry-test-{i}',
                description='Test',
            )
            for i in range(3)
        ]
        mock_info = control.NextCommitsInfo(
            commits=['fake'], merge_found=True, advance_to='abc123')
        with mock.patch.object(control, 'run_git'):
            with mock.patch.object(gitlab, 'get_merged_pickman_mrs',
                                   return_value=[]):
                with mock.patch.object(gitlab, 'get_open_pickman_mrs',
                                       return_value=mock_mrs):
                    with mock.patch.object(
                            control, '_prepare_get_commits',
                            return_value=(mock_info, None)):
                        with mock.patch.object(control, 'do_apply') \
                                as mock_apply:
                            args = argparse.Namespace(
                                cmd='step', source='us/next', remote='ci',
                                target='master', max_mrs=3, fix_retries=3)
                            with terminal.capture():
                                ret = control.do_step(args, None)

        # With 3 open MRs and max_mrs=3, should not create new MR
        self.assertEqual(ret, 0)
        mock_apply.assert_not_called()


class TestParseReview(unittest.TestCase):
    """Tests for review command argument parsing."""

    def test_parse_review_defaults(self):
        """Test parsing review command with defaults."""
        args = pickman.parse_args(['review'])
        self.assertEqual(args.cmd, 'review')
        self.assertEqual(args.remote, 'ci')

    def test_parse_review_with_remote(self):
        """Test parsing review command with custom remote."""
        args = pickman.parse_args(['review', '-r', 'origin'])
        self.assertEqual(args.cmd, 'review')
        self.assertEqual(args.remote, 'origin')


class TestReview(unittest.TestCase):
    """Tests for review command."""

    def test_review_no_mrs(self):
        """Test review when no open MRs found."""
        with mock.patch.object(gitlab, 'get_open_pickman_mrs',
                               return_value=[]):
            args = argparse.Namespace(cmd='review', remote='ci')
            with terminal.capture():
                ret = control.do_review(args, None)

        self.assertEqual(ret, 0)

    def test_review_gitlab_error(self):
        """Test review when GitLab API returns error."""
        with mock.patch.object(gitlab, 'get_open_pickman_mrs',
                               return_value=None):
            args = argparse.Namespace(cmd='review', remote='ci')
            with terminal.capture():
                ret = control.do_review(args, None)

        self.assertEqual(ret, 1)


class TestUpdateHistoryWithReview(unittest.TestCase):
    """Tests for update_history function."""

    def setUp(self):
        """Set up test fixtures."""
        self.test_dir = tempfile.mkdtemp()
        self.orig_dir = os.getcwd()
        os.chdir(self.test_dir)

        # Initialize git repo
        subprocess.run(['git', 'init'], check=True, capture_output=True)
        subprocess.run(['git', 'config', 'user.email', 'test@test.com'],
                       check=True, capture_output=True)
        subprocess.run(['git', 'config', 'user.name', 'Test'],
                       check=True, capture_output=True)

    def tearDown(self):
        """Clean up test fixtures."""
        os.chdir(self.orig_dir)
        shutil.rmtree(self.test_dir)

    def test_update_history(self):
        """Test that review handling is appended to history."""
        comments = [
            gitlab.MrComment(id=1, author='reviewer1',
                                 body='Please fix the indentation here',
                                 created_at='2025-01-01', resolvable=True,
                                 resolved=False),
            gitlab.MrComment(id=2, author='reviewer2', body='Add a docstring',
                                 created_at='2025-01-01', resolvable=True,
                                 resolved=False),
        ]
        conversation_log = 'Fixed indentation and added docstring.'

        control.update_history('cherry-abc123', comments,
                                           conversation_log)

        # Check history file was created
        self.assertTrue(os.path.exists(control.HISTORY_FILE))

        content = tools.read_file(control.HISTORY_FILE, binary=False)

        self.assertIn('### Review:', content)
        self.assertIn('Branch: cherry-abc123', content)
        self.assertIn('reviewer1', content)
        self.assertIn('reviewer2', content)
        self.assertIn('Fixed indentation', content)

    def test_update_history_appends(self):
        """Test that review handling appends to existing history."""
        # Create existing history
        tools.write_file(control.HISTORY_FILE,
                         'Existing history content\n', binary=False)
        subprocess.run(['git', 'add', control.HISTORY_FILE],
                       check=True, capture_output=True)
        subprocess.run(['git', 'commit', '-m', 'Initial'],
                       check=True, capture_output=True)

        comms = [gitlab.MrComment(id=1, author='reviewer', body='Fix this',
                                      created_at='2025-01-01', resolvable=True,
                                      resolved=False)]
        control.update_history('cherry-xyz', comms, 'Fixed it')

        content = tools.read_file(control.HISTORY_FILE, binary=False)

        self.assertIn('Existing history content', content)
        self.assertIn('### Review:', content)


class TestBuildReviewPrompt(unittest.TestCase):
    """Tests for the review agent's prompt"""

    def test_no_push(self):
        """Test that the agent leaves pushing to pickman"""
        prompt = agent.build_review_prompt(
            42, 'cherry-abc', 'address comments', '', '', '', ['comment'],
            False, 'ci', 'master')
        self.assertIn("Do NOT push the branch: pickman pushes it to "
                      "'cherry-abc'", prompt)
        self.assertNotIn('push-branch', prompt)


class TestProcessMrReviewsCommentTracking(unittest.TestCase):
    """Tests for comment tracking in process_mr_reviews."""

    def setUp(self):
        """Set up test fixtures."""
        fd, self.db_path = tempfile.mkstemp(suffix='.db')
        os.close(fd)
        os.unlink(self.db_path)
        self.test_dir = tempfile.mkdtemp()
        self.cancel = None
        self.orig_dir = os.getcwd()
        os.chdir(self.test_dir)

        # Initialize git repo
        subprocess.run(['git', 'init'], check=True, capture_output=True)
        subprocess.run(['git', 'config', 'user.email', 'test@test.com'],
                       check=True, capture_output=True)
        subprocess.run(['git', 'config', 'user.name', 'Test'],
                       check=True, capture_output=True)

    def tearDown(self):
        """Clean up test fixtures."""
        os.chdir(self.orig_dir)
        shutil.rmtree(self.test_dir)
        if os.path.exists(self.db_path):
            os.unlink(self.db_path)
        database.Database.instances.clear()

    def test_skips_processed_comments(self):
        """Test that already-processed comments are skipped."""
        with terminal.capture():
            dbs = database.Database(self.db_path)
            dbs.start()

            # Mark comment as processed
            dbs.comment_mark_processed(100, 1)
            dbs.commit()

            mrs = [gitlab.PickmanMr(
                iid=100,
                title='[pickman] Test MR',
                source_branch='cherry-test',
                description='Test',
                web_url='https://gitlab.com/mr/100',
            )]

            # Comment 1 is processed, comment 2 is new
            comments = [
                gitlab.MrComment(id=1, author='reviewer', body='Old comment',
                                     created_at='2025-01-01', resolvable=True,
                                     resolved=False),
                gitlab.MrComment(id=2, author='reviewer', body='New comment',
                                     created_at='2025-01-01', resolvable=True,
                                     resolved=False),
            ]

            with mock.patch.object(control, 'run_git'):
                with mock.patch.object(gitlab, 'get_mr_comments',
                                       return_value=comments):
                    with mock.patch.object(agent, 'handle_mr_comments',
                                           return_value=(True, 'Done')) as moc:
                        with mock.patch.object(gitlab, 'update_mr_desc'), \
                             mock.patch.object(control, 'update_history'), \
                             mock.patch.object(control, '_push_with_ci',
                                               return_value='') as push:
                            control.process_mr_reviews('ci', mrs, dbs)

            # The result is pushed by pickman, with no note to post
            push.assert_called_once_with('ci', mrs[0], dbs)

            # Agent should only receive the new comment
            call_args = moc.call_args
            passed_comments = call_args[0][2]
            self.assertEqual(len(passed_comments), 1)
            self.assertEqual(passed_comments[0].id, 2)

            dbs.close()

    def _review_rebase(self, has_conflicts, needs_rebase, comments=()):
        """Process an MR which may need rebasing, returning the agent mock

        Args:
            has_conflicts (bool): Whether the MR has conflicts
            needs_rebase (bool): Whether the MR is behind its target
            comments (list of MrComment): Unresolved comments on the MR

        Returns:
            tuple: (Mock, Mock) for the agent and for replies to the MR
        """
        with terminal.capture():
            dbs = database.Database(self.db_path)
            dbs.start()
            mrs = [gitlab.PickmanMr(
                iid=100,
                title='[pickman] Test MR',
                source_branch='cherry-test',
                description='Test',
                web_url='https://gitlab.com/mr/100',
                has_conflicts=has_conflicts,
                needs_rebase=needs_rebase,
            )]
            with mock.patch.object(control, 'run_git'), \
                 mock.patch.object(control, 'history_only_conflict',
                                   return_value=False), \
                 mock.patch.object(gitlab, 'get_mr_comments',
                                   return_value=list(comments)), \
                 mock.patch.object(agent, 'handle_mr_comments',
                                   return_value=(True, 'Rebased')) as m_agent, \
                 mock.patch.object(gitlab, 'update_mr_desc'), \
                 mock.patch.object(control, 'update_history'), \
                 mock.patch.object(control, '_push_with_ci',
                                   return_value='\n\nStarted pipeline 9'), \
                 mock.patch.object(gitlab, 'reply_to_mr') as reply:
                control.process_mr_reviews('ci', mrs, dbs)
            dbs.close()
        return m_agent, reply

    def test_rebase_without_comments(self):
        """Test that MRs with conflicts trigger the agent without comments"""
        m_agent, reply = self._review_rebase(True, True)

        # The note about the pipeline goes on the MR
        reply.assert_called_once_with('ci', 100, 'Started pipeline 9')
        m_agent.assert_called_once()
        call_kwargs = m_agent.call_args[1]
        self.assertTrue(call_kwargs.get('needs_rebase'))
        self.assertTrue(call_kwargs.get('has_conflicts'))

    def test_behind_without_comments(self):
        """Test that an MR which is only behind its target is left alone"""
        m_agent, reply = self._review_rebase(False, True)
        m_agent.assert_not_called()
        reply.assert_not_called()

    def test_behind_with_comments(self):
        """Test that an MR with comments is rebased while it is changed"""
        comment = gitlab.MrComment(id=1, author='reviewer', body='Fix this',
                                   created_at='2025-01-01', resolvable=True,
                                   resolved=False)
        m_agent, _ = self._review_rebase(False, True, [comment])
        call_kwargs = m_agent.call_args[1]
        self.assertTrue(call_kwargs.get('needs_rebase'))
        self.assertFalse(call_kwargs.get('has_conflicts'))

    def test_review_push_fails(self):
        """Test that the branch is checked out and a failed push reported"""
        comment = gitlab.MrComment(id=1, author='reviewer', body='Fix this',
                                   created_at='2025-01-01', resolvable=True,
                                   resolved=False)
        calls = []

        def run_git(args):
            calls.append(args)
            return ''

        def handle(*_args, **_kwargs):
            calls.append('agent')
            return True, 'Done'

        mrs = [gitlab.PickmanMr(
            iid=100, title='[pickman] Test MR', source_branch='cherry-test',
            description='Test', web_url='https://gitlab.com/mr/100',
            has_conflicts=False, needs_rebase=False)]
        with terminal.capture():
            dbs = database.Database(self.db_path)
            dbs.start()
            with mock.patch.object(control, 'run_git', side_effect=run_git), \
                 mock.patch.object(gitlab, 'get_mr_comments',
                                   return_value=[comment]), \
                 mock.patch.object(agent, 'handle_mr_comments',
                                   side_effect=handle), \
                 mock.patch.object(gitlab, 'update_mr_desc'), \
                 mock.patch.object(control, 'update_history'), \
                 mock.patch.object(control, '_push_with_ci',
                                   side_effect=command.CommandExc(
                                       'push', None)), \
                 mock.patch.object(gitlab, 'reply_to_mr') as reply:
                self.assertEqual(
                    1, control.process_mr_reviews('ci', mrs, dbs))
            self.assertTrue(dbs.comment_is_processed(100, 1))
            dbs.close()

        # The agent need not check out the branch itself
        self.assertLess(calls.index(['checkout', 'cherry-test']),
                        calls.index('agent'))
        reply.assert_called_once_with(
            'ci', 100, 'Cannot push the review changes to the branch. Please '
            "check the branch; pickman's log has the error.")

    def test_failed_review_abandons_rebase(self):
        """Test that a rebase left by a failed agent does not stop pickman"""
        def git(*args):
            subprocess.run(['git'] + list(args), check=False,
                           capture_output=True)

        def write_and_commit(text, msg):
            tools.write_file('file.txt', text, binary=False)
            git('commit', '-qam', msg)

        tools.write_file('file.txt', 'base', binary=False)
        git('add', 'file.txt')
        git('commit', '-qm', 'base')
        git('branch', '-M', 'main')
        git('checkout', '-qb', 'cherry-test')
        write_and_commit('mr', 'mr change')
        git('checkout', '-q', 'main')
        write_and_commit('target', 'target change')

        def blocked_agent(*_args, **_kwargs):
            # The agent stops at a conflict partway through its rebase
            git('checkout', '-q', 'cherry-test')
            git('rebase', 'main')
            self.assertTrue(control._rebase_in_progress())
            return False, 'blocked'

        real_run_git = control.run_git

        def run_git(args):
            # There is no remote to fetch from
            if args[0] != 'fetch':
                return real_run_git(args)
            return ''

        mrs = [gitlab.PickmanMr(
            iid=100, title='[pickman] Test MR', source_branch='cherry-test',
            description='Test', web_url='https://gitlab.com/mr/100',
            has_conflicts=True, needs_rebase=True)]
        with terminal.capture():
            dbs = database.Database(self.db_path)
            dbs.start()
            with mock.patch.object(control, 'run_git', side_effect=run_git), \
                 mock.patch.object(gitlab, 'get_mr_comments',
                                   return_value=[]), \
                 mock.patch.object(agent, 'handle_mr_comments',
                                   side_effect=blocked_agent):
                self.assertEqual(
                    1, control.process_mr_reviews('ci', mrs, dbs))
            dbs.close()

        self.assertFalse(control._rebase_in_progress())
        self.assertEqual('main', control.run_git(
            ['rev-parse', '--abbrev-ref', 'HEAD']))

    def _review_subtree(self, comments=(), pulled=True, push_error=None):
        """Process a subtree MR which has conflicts

        Args:
            comments (list of MrComment): Unresolved comments on the MR
            pulled (bool): Whether pulling the subtree update succeeds
            push_error (Exception): Error for the push to raise, or None

        Returns:
            tuple: (Mock, Mock, Mock) for the agent, for pushes and for
                replies to the MR
        """
        mrs = [gitlab.PickmanMr(
            iid=100,
            title=("[pickman] Subtree merge tag 'v7.2-dts' of dts repo [1] "
                   'into dts/upstream'),
            source_branch='cherry-test',
            description='Test',
            web_url='https://gitlab.com/mr/100',
            has_conflicts=True,
            needs_rebase=True,
        )]
        with terminal.capture():
            dbs = database.Database(self.db_path)
            dbs.start()
            with mock.patch.object(control, 'run_git'), \
                 mock.patch.object(gitlab, 'get_mr_comments',
                                   return_value=list(comments)), \
                 mock.patch.object(control, '_subtree_pull',
                                   return_value=pulled) as pull, \
                 mock.patch.object(agent, 'handle_mr_comments',
                                   return_value=(True, 'Done')) as m_agent, \
                 mock.patch.object(gitlab, 'update_mr_desc'), \
                 mock.patch.object(control, 'update_history'), \
                 mock.patch.object(control, '_push_with_ci',
                                   return_value=''), \
                 mock.patch.object(gitlab, 'push_branch',
                                   side_effect=push_error) as push, \
                 mock.patch.object(gitlab, 'get_busy_pipelines',
                                   return_value=[7]), \
                 mock.patch.object(gitlab, 'cancel_pipeline') as self.cancel, \
                 mock.patch.object(gitlab, 'reply_to_mr') as reply:
                self.assertEqual(
                    1, control.process_mr_reviews('ci', mrs, dbs))
            pull.assert_called_once_with('dts', 'v7.2-dts')
            dbs.close()
        return m_agent, push, reply

    def test_review_recreates_subtree(self):
        """Test that a subtree MR is pulled again, not rebased by the agent"""
        m_agent, push, reply = self._review_subtree()
        m_agent.assert_not_called()
        push.assert_called_once_with('ci', 'cherry-test', force=True,
                                     skip_ci=False)
        reply.assert_not_called()

        # The pipeline for the older version is cancelled
        self.cancel.assert_called_once_with('ci', 7)

    def test_review_subtree_push_fails(self):
        """Test that a subtree update which cannot be pushed is reported"""
        _, _, reply = self._review_subtree(
            push_error=command.CommandExc('push', None))
        self.cancel.assert_not_called()
        reply.assert_called_once_with(
            'ci', 100, 'Cannot push the subtree update to the branch. Please '
            "check the branch; pickman's log has the error.")

    def test_review_subtree_with_comments(self):
        """Test that the agent handles comments on a recreated subtree MR"""
        comment = gitlab.MrComment(id=1, author='reviewer', body='Fix this',
                                   created_at='2025-01-01', resolvable=True,
                                   resolved=False)
        m_agent, push, _ = self._review_subtree([comment])
        call_kwargs = m_agent.call_args[1]
        self.assertFalse(call_kwargs.get('needs_rebase'))
        self.assertFalse(call_kwargs.get('has_conflicts'))
        push.assert_not_called()

    def test_review_subtree_fails(self):
        """Test that a failed subtree update leaves the MR alone"""
        m_agent, push, _ = self._review_subtree(pulled=False)
        m_agent.assert_not_called()
        push.assert_not_called()

    def test_skips_mr_no_rebase_no_comments(self):
        """Test that MRs without rebase need or comments are skipped."""
        with terminal.capture():
            dbs = database.Database(self.db_path)
            dbs.start()

            # MR has no comments and doesn't need rebase
            mrs = [gitlab.PickmanMr(
                iid=100,
                title='[pickman] Test MR',
                source_branch='cherry-test',
                description='Test',
                web_url='https://gitlab.com/mr/100',
                has_conflicts=False,
                needs_rebase=False,
            )]

            with mock.patch.object(control, 'run_git'):
                with mock.patch.object(gitlab, 'get_mr_comments',
                                       return_value=[]):
                    with mock.patch.object(agent, 'handle_mr_comments',
                                           return_value=(True, 'Done')) as moc:
                        control.process_mr_reviews('ci', mrs, dbs)

            # Agent should NOT be called
            moc.assert_not_called()

            dbs.close()


class TestPollSource(unittest.TestCase):
    """Tests for switching the poll between the main and next branches"""

    def setUp(self):
        """Set up a repo with a main branch at -rc1 and a next branch"""
        self.test_dir = tempfile.mkdtemp()
        self.orig_dir = os.getcwd()
        _git_init(self.test_dir)
        os.chdir(self.test_dir)
        _git(self.test_dir, 'commit', '-q', '--allow-empty', '-m', 'base')
        _git(self.test_dir, 'branch', '-m', 'main')
        self.rc1 = self._commit('Prepare v2027.01-rc1', 'v2027.01-rc1')
        _git(self.test_dir, 'branch', 'next')
        self.fix_a = self._commit('fix: a')
        self.dbs = database.Database(os.path.join(self.test_dir, 'p.db'))
        self.dbs.start()
        self.dbs.source_set('main', self.fix_a)
        self.dbs.commit()

    def tearDown(self):
        """Remove the repo"""
        self.dbs.close()
        database.Database.instances.clear()
        os.chdir(self.orig_dir)
        shutil.rmtree(self.test_dir)

    def _commit(self, subject, tag=None, branch='main'):
        """Add an empty commit to a branch, with a tag if given"""
        _git(self.test_dir, 'checkout', '-q', branch)
        _git(self.test_dir, 'commit', '-q', '--allow-empty', '-m', subject)
        if tag:
            _git(self.test_dir, 'tag', tag)
        return _git(self.test_dir, 'rev-parse', 'HEAD')

    def _merge(self, branch, ref, subject):
        """Merge a ref into a branch"""
        _git(self.test_dir, 'checkout', '-q', branch)
        _git(self.test_dir, 'merge', '-q', '--no-ff', '-m', subject, ref)
        return _git(self.test_dir, 'rev-parse', 'HEAD')

    def _choose(self):
        """Choose the branch, returning it, the tip and the output"""
        tout.init(tout.INFO)
        try:
            with terminal.capture() as (stdout, _):
                source, tip = control.poll_source(self.dbs, 'main', 'next')
        finally:
            tout.init(tout.WARNING)
        return source, tip, stdout.getvalue()

    def test_rc2_tag(self):
        """Test finding the -rc2 tag of the coming release"""
        self.assertIsNone(control.rc2_tag('main'))
        self._commit('Prepare v2027.01-rc2', 'v2027.01-rc2')
        self._commit('Prepare v2027.01-rc3', 'v2027.01-rc3')
        self.assertEqual('v2027.01-rc2', control.rc2_tag('main'))

        # A release starts a new cycle, which has no -rc2 yet
        self._commit('Prepare v2027.01', 'v2027.01')
        self.assertIsNone(control.rc2_tag('main'))
        self._commit('Prepare v2027.04-rc1', 'v2027.04-rc1')
        self.assertIsNone(control.rc2_tag('main'))

        # Other tags and branches with no tags are ignored
        self._commit('Other', 'v1.0')
        self.assertIsNone(control.rc2_tag('main'))
        _git(self.test_dir, 'checkout', '-q', '--orphan', 'bare')
        _git(self.test_dir, 'commit', '-q', '--allow-empty', '-m', 'x')
        self.assertIsNone(control.rc2_tag('bare'))

    def test_cycle(self):
        """Test following a release cycle from -rc1 to the release"""
        self.assertEqual(('main', None, ''), self._choose())
        self.assertEqual('main', self.dbs.setting_get(control.POLL_SOURCE))

        # At -rc2, pick nothing past it
        rc2 = self._commit('Prepare v2027.01-rc2', 'v2027.01-rc2')
        self._commit('fix: b')
        self.assertEqual(('main', 'v2027.01-rc2', ''), self._choose())
        # pylint: disable-next=protected-access
        info, _ = control._prepare_get_commits(self.dbs, 'main', None,
                                               'master', 'v2027.01-rc2')
        self.assertEqual([rc2], [c.hash for c in info.commits])

        # Switch once next has -rc2
        self._commit('feat: x', branch='next')
        self.assertEqual(('main', 'v2027.01-rc2', ''), self._choose())
        self._merge('next', 'v2027.01-rc2',
                    "Merge tag 'v2027.01-rc2' into next")
        self.dbs.source_set('main', rc2)
        source, tip, out = self._choose()
        self.assertEqual(('next', None), (source, tip))
        self.assertIn(f"Switching from 'main' to 'next' at {rc2[:12]}: "
                      'v2027.01-rc2 is in next', out)
        self.assertEqual(rc2, self.dbs.source_get('next'))
        self.assertEqual('next', self.dbs.setting_get(control.POLL_SOURCE))

        # Stay on next until the release, when main has all of next
        self._commit('Prepare v2027.01-rc3', 'v2027.01-rc3')
        self.assertEqual(('next', None, ''), self._choose())
        feat = self._commit('feat: y', branch='next')
        self.dbs.source_set('next', feat)
        self._commit('Prepare v2027.01', 'v2027.01')
        self.assertEqual(('next', None, ''), self._choose())
        self._merge('main', 'next', "Merge branch 'next'")
        source, tip, out = self._choose()
        self.assertEqual(('main', None), (source, tip))
        self.assertIn(f"Switching from 'next' to 'main' at {feat[:12]}: "
                      'main has all of next', out)
        self.assertEqual(feat, self.dbs.source_get('main'))
        self.assertEqual(('main', None, ''), self._choose())

    def test_fast_forward(self):
        """Test staying on next when it only has -rc2 so far"""
        rc2 = self._commit('Prepare v2027.01-rc2', 'v2027.01-rc2')
        _git(self.test_dir, 'branch', '-f', 'next', rc2)
        self.dbs.source_set('main', rc2)
        self.assertEqual('next', self._choose()[0])
        self.assertEqual('next', self._choose()[0])

    def test_main_past_rc2(self):
        """Test switching when main is already picked past -rc2"""
        self._commit('Prepare v2027.01-rc2', 'v2027.01-rc2')
        feat = self._commit('feat: x', branch='next')
        merge = self._merge('next', 'v2027.01-rc2',
                            "Merge tag 'v2027.01-rc2' into next")
        feat_z = self._commit('feat: z', branch='next')
        fix_b = self._commit('fix: b')

        # A main branch with no position yet stays put
        _git(self.test_dir, 'branch', 'other', 'main')
        self.assertEqual(('other', 'v2027.01-rc2'),
                         control.poll_source(self.dbs, 'other', 'next'))
        self.dbs.setting_set(control.POLL_SOURCE, 'main')

        self.dbs.source_set('main', fix_b)
        source, tip, out = self._choose()
        self.assertEqual(('next', None), (source, tip))
        self.assertIn(f"Switching from 'main' to 'next' at {fix_b[:12]}",
                      out)

        # Only next's own commits are picked, not those from main
        # pylint: disable-next=protected-access
        info, _ = control._prepare_get_commits(self.dbs, 'next', None,
                                               'master')
        self.assertEqual([feat, merge], [c.hash for c in info.commits])
        self.dbs.source_set('next', info.advance_to)
        # pylint: disable-next=protected-access
        info, _ = control._prepare_get_commits(self.dbs, 'next', None,
                                               'master')
        self.assertEqual([feat_z], [c.hash for c in info.commits])

    def test_other_setting(self):
        """Test starting on main if the setting names another branch"""
        self.dbs.setting_set(control.POLL_SOURCE, 'us/master')
        self.assertEqual(('main', None, ''), self._choose())
        self.assertEqual('main', self.dbs.setting_get(control.POLL_SOURCE))

    def test_poll(self):
        """Test that each round of the poll chooses the branch"""
        self._commit('Prepare v2027.01-rc2', 'v2027.01-rc2')
        seen = []

        def mock_step(args, _dbs):
            if len(seen) == 2:
                raise KeyboardInterrupt
            seen.append((args.source, args.tip))
            self._merge('next', 'v2027.01-rc2',
                        "Merge tag 'v2027.01-rc2' into next")
            return 0

        args = argparse.Namespace(cmd='poll', source='main', interval=0,
                                  remote='ci', target='master', next='next')
        tout.init(tout.INFO)
        try:
            with mock.patch.object(control, 'do_step', mock_step), \
                    mock.patch('time.sleep'), \
                    terminal.capture() as (stdout, _):
                control.do_poll(args, self.dbs)
        finally:
            tout.init(tout.WARNING)
        self.assertEqual([('main', 'v2027.01-rc2'), ('next', None)], seen)
        self.assertIn("Picking from 'main' up to v2027.01-rc2",
                      stdout.getvalue())
        self.assertNotIn('up to None', stdout.getvalue())

        # Without --next the poll stays on its source
        args.next = None
        args.source = 'main'
        seen.clear()
        with mock.patch.object(control, 'do_step', mock_step), \
                mock.patch('time.sleep'), terminal.capture():
            control.do_poll(args, self.dbs)
        self.assertEqual([('main', None), ('main', None)], seen)


class TestParsePoll(unittest.TestCase):
    """Tests for poll command argument parsing."""

    def test_parse_poll_defaults(self):
        """Test parsing poll command with defaults."""
        args = pickman.parse_args(['poll', 'us/next'])
        self.assertEqual(args.cmd, 'poll')
        self.assertEqual(args.source, 'us/next')
        self.assertEqual(args.interval, 300)
        self.assertEqual(args.max_mrs, 5)
        self.assertEqual(args.remote, 'ci')
        self.assertEqual(args.target, 'master')
        self.assertIsNone(args.next)

    def test_parse_poll_with_options(self):
        """Test parsing poll command with all options."""
        args = pickman.parse_args([
            'poll', 'us/next',
            '-i', '60', '-m', '3', '-r', 'origin', '-t', 'main', '-n', 'us/x'
        ])
        self.assertEqual('us/x', args.next)
        self.assertEqual(args.cmd, 'poll')
        self.assertEqual(args.source, 'us/next')
        self.assertEqual(args.interval, 60)
        self.assertEqual(args.max_mrs, 3)
        self.assertEqual(args.remote, 'origin')
        self.assertEqual(args.target, 'main')


class TestPoll(unittest.TestCase):
    """Tests for poll command."""

    def setUp(self):
        self.orig_dir = os.getcwd()
        self.test_dir = tempfile.mkdtemp()
        os.chdir(self.test_dir)
        tout.init(tout.INFO)

    def tearDown(self):
        tout.init(tout.WARNING)
        os.chdir(self.orig_dir)
        shutil.rmtree(self.test_dir)

    def _poll(self, steps, interval=0, dbs=None, sleep=None):
        """Run a poll whose rounds are given functions

        Args:
            steps (list of callable): Function to call for each round,
                returning the step's exit code; the round after the last
                raises KeyboardInterrupt
            interval (int): Interval between rounds
            dbs (Database): Database to pass to the poll
            sleep (callable): Side effect for time.sleep()

        Returns:
            tuple:
                int: Exit code from the poll
                int: Number of rounds run
                str: Output from the poll
                str: Errors from the poll
        """
        rounds = []

        def mock_step(_args, _dbs):
            if len(rounds) == len(steps):
                raise KeyboardInterrupt
            rounds.append(True)
            return steps[len(rounds) - 1]()

        args = argparse.Namespace(cmd='poll', source='us/next',
                                  interval=interval, remote='ci',
                                  target='master', next=None)
        with mock.patch.object(control, 'do_step', mock_step), \
                mock.patch('time.sleep', side_effect=sleep):
            with terminal.capture() as (stdout, stderr):
                ret = control.do_poll(args, dbs)
        return ret, len(rounds), stdout.getvalue(), stderr.getvalue()

    def test_poll_stops_on_keyboard_interrupt(self):
        """Test poll stops gracefully on KeyboardInterrupt."""
        ret, rounds, out, _ = self._poll([lambda: 0])
        self.assertEqual(ret, 0)
        self.assertEqual(rounds, 1)
        self.assertIn('Polling stopped by user', out)

    def test_poll_continues_on_step_error(self):
        """Test poll continues when step returns non-zero."""
        ret, rounds, _, err = self._poll([lambda: 1, lambda: 0])
        self.assertEqual(ret, 0)
        self.assertEqual(rounds, 2)
        self.assertIn('returned 1', err)

    def _repo(self):
        """Set up a git repo in the test directory, on branch master

        Returns:
            str: Hash of the commit on master
        """
        _git_init(self.test_dir)
        tools.write_file(os.path.join(self.test_dir, 'a.c'), 'one\n',
                         binary=False)
        _git(self.test_dir, 'add', '-A')
        _git(self.test_dir, 'commit', '-q', '-m', 'Initial')
        return _git(self.test_dir, 'rev-parse', 'HEAD')

    @staticmethod
    def _fail_fetch():
        """Fail to fetch, as when the server refuses the SSH connection"""
        result = command.CommandResult(
            stderr='ssh: connect to host concept.deinde.dev port 22: '
            'Connection refused\n', return_code=128)
        exc = command.CommandExc("Error running 'git fetch ci'", result)
        with mock.patch.object(command, 'output', side_effect=exc):
            control.run_git(['fetch', 'ci'])

    def test_poll_survives_failed_command(self):
        """Test that a failed git command does not end the poll"""
        self._repo()
        ret, rounds, out, err = self._poll([self._fail_fetch, lambda: 0])
        self.assertEqual(0, ret)
        self.assertEqual(2, rounds)
        self.assertIn("Round failed: Error running 'git fetch ci'", err)
        self.assertIn('Connection refused', err)
        self.assertIn('step returned 1', err)
        self.assertIn('Sleeping', out)
        self.assertNotIn('stopping', err)

    def test_poll_stops_in_progress(self):
        """Test that a failure which leaves git part way through stops"""
        chash = self._repo()
        git_dir = os.path.join(self.test_dir, '.git')

        def rebase():
            os.mkdir(os.path.join(git_dir, 'rebase-merge'))

        def cherry_pick():
            tools.write_file(os.path.join(git_dir, 'CHERRY_PICK_HEAD'),
                             f'{chash}\n', binary=False)

        def detach():
            _git(self.test_dir, 'checkout', '-q', '--detach')

        for leave, state in ((rebase, 'a rebase'),
                             (cherry_pick, 'a cherry-pick'),
                             (detach, 'a detached HEAD')):
            with self.subTest(state=state):
                shutil.rmtree(git_dir)
                self._repo()

                def fail(_args, _dbs, leave=leave):
                    leave()
                    self._fail_fetch()

                args = argparse.Namespace(cmd='poll', source='us/next',
                                          interval=0, remote='ci',
                                          target='master', next=None)
                with mock.patch.object(control, 'do_step', fail), \
                        terminal.capture() as (_, stderr):
                    with self.assertRaises(command.CommandExc):
                        control.do_poll(args, None)
                self.assertIn('Connection refused', stderr.getvalue())
                self.assertIn(f'stopping: {state} left in progress',
                              stderr.getvalue())

    def test_poll_stops_on_bug(self):
        """Test that an exception other than a failed command ends the poll"""
        def bug():
            raise ValueError('bug')

        with self.assertRaises(ValueError):
            self._poll([bug, lambda: 0])

    def test_request(self):
        """Test that stop and restart leave a request for the poll"""
        with terminal.capture() as (stdout, _):
            self.assertEqual(0, control.do_stop(None, None))
        self.assertEqual('stop', tools.read_file(control.REQUEST_FNAME,
                                                 binary=False))
        self.assertIn("Asked 'poll' to stop", stdout.getvalue())
        with terminal.capture():
            self.assertEqual(0, control.do_restart(None, None))
        self.assertEqual('restart', tools.read_file(control.REQUEST_FNAME,
                                                    binary=False))

    def test_parse(self):
        """Test parsing the stop and restart commands"""
        self.assertEqual('stop', pickman.parse_args(['stop']).cmd)
        self.assertEqual('restart', pickman.parse_args(['restart']).cmd)

    def _request(self, request):
        """Make a request of the poll, returning 0 like a step"""
        tools.write_file(control.REQUEST_FNAME, request, binary=False)
        return 0

    def test_stop_after_round(self):
        """Test that a request made during a round stops the poll after it"""
        ret, rounds, out, _ = self._poll([lambda: self._request('stop'),
                                          lambda: 0])
        self.assertEqual(0, ret)
        self.assertEqual(1, rounds)
        self.assertIn('Stopping at request', out)
        self.assertNotIn('Sleeping', out)
        self.assertFalse(os.path.exists(control.REQUEST_FNAME))

    def test_stop_while_sleeping(self):
        """Test that a request made during the sleep stops the poll early"""
        sleeps = []

        def sleep(secs):
            sleeps.append(secs)
            if len(sleeps) == 2:
                self._request('stop')

        ret, rounds, out, _ = self._poll([lambda: 0, lambda: 0],
                                         interval=300, sleep=sleep)
        self.assertEqual(0, ret)
        self.assertEqual(1, rounds)
        self.assertEqual([control.REQUEST_CHECK] * 2, sleeps)
        self.assertIn('Stopping at request', out)

    def test_restart(self):
        """Test that a restart request runs pickman again"""
        dbs = mock.Mock()
        with mock.patch.object(os, 'execv') as execv:
            ret, rounds, out, _ = self._poll(
                [lambda: self._request('restart'), lambda: 0], dbs=dbs)

        # The mock execv() returns, so the poll carries on to the next round
        self.assertEqual(0, ret)
        self.assertEqual(2, rounds)
        self.assertIn('Restarting at request', out)
        dbs.close.assert_called_once_with()
        execv.assert_called_once_with(sys.executable,
                                      [sys.executable] + sys.argv)

    def test_unknown_request(self):
        """Test that an unknown request is reported and ignored"""
        ret, rounds, _, err = self._poll([lambda: self._request('bogus'),
                                          lambda: 0])
        self.assertEqual(0, ret)
        self.assertEqual(2, rounds)
        self.assertIn("Ignoring unknown request 'bogus'", err)
        self.assertFalse(os.path.exists(control.REQUEST_FNAME))

    def test_stale_request(self):
        """Test that a request left before the poll starts is dropped"""
        self._request('stop')
        ret, rounds, _, _ = self._poll([lambda: 0, lambda: 0])
        self.assertEqual(0, ret)
        self.assertEqual(2, rounds)

    def test_sigterm(self):
        """Test that SIGTERM stops the poll once its round is done"""
        orig = signal.getsignal(signal.SIGTERM)

        def step():
            signal.getsignal(signal.SIGTERM)(signal.SIGTERM, None)
            return 0

        ret, rounds, out, _ = self._poll([step, lambda: 0])
        self.assertEqual(0, ret)
        self.assertEqual(1, rounds)
        self.assertIn('Got SIGTERM', out)
        self.assertIn('Stopping at request', out)
        self.assertIs(orig, signal.getsignal(signal.SIGTERM))


class TestParseInstruction(unittest.TestCase):
    """Tests for parse_instruction function."""

    def test_pickman_skip(self):
        """Test 'pickman skip' format."""
        self.assertEqual(control.parse_instruction('pickman skip'), 'skip')

    def test_pickman_colon_skip(self):
        """Test 'pickman: skip' format."""
        self.assertEqual(control.parse_instruction('pickman: skip'), 'skip')

    def test_at_pickman_skip(self):
        """Test '@pickman skip' format."""
        self.assertEqual(control.parse_instruction('@pickman skip'), 'skip')

    def test_at_pickman_colon_skip(self):
        """Test '@pickman: skip' format."""
        self.assertEqual(control.parse_instruction('@pickman: skip'), 'skip')

    def test_pickman_unskip(self):
        """Test 'pickman unskip' format."""
        self.assertEqual(control.parse_instruction('pickman unskip'), 'unskip')

    def test_at_pickman_unskip(self):
        """Test '@pickman unskip' format."""
        self.assertEqual(control.parse_instruction('@pickman unskip'), 'unskip')

    def test_case_insensitive(self):
        """Test case insensitivity."""
        self.assertEqual(control.parse_instruction('PICKMAN SKIP'), 'skip')
        self.assertEqual(control.parse_instruction('Pickman: Skip'), 'skip')

    def test_in_longer_text(self):
        """Test instruction embedded in longer comment."""
        body = 'Please pickman skip this MR, it does not apply'
        self.assertEqual(control.parse_instruction(body), 'skip')

    def test_no_instruction(self):
        """Test comment without pickman instruction."""
        self.assertIsNone(control.parse_instruction('Just a regular comment'))

    def test_pickman_without_command(self):
        """Test 'pickman' alone without a command."""
        self.assertIsNone(control.parse_instruction('pickman'))

    def test_has_instruction(self):
        """Test has_instruction helper."""
        self.assertTrue(control.has_instruction('pickman skip', 'skip'))
        self.assertTrue(control.has_instruction('@pickman: unskip', 'unskip'))
        self.assertFalse(control.has_instruction('pickman skip', 'unskip'))
        self.assertFalse(control.has_instruction('regular comment', 'skip'))


class TestFormatHistorySummary(unittest.TestCase):
    """Tests for format_history function."""

    def test_format_history(self):
        """Test formatting history summary."""
        commits = [
            control.CommitInfo('aaa111', 'aaa111a', 'First commit', 'Author 1'),
            control.CommitInfo('bbb222', 'bbb222b', 'Second one', 'Author 2'),
        ]
        result = control.format_history('us/next', commits, 'cherry-abc')

        self.assertIn('us/next', result)
        self.assertIn('Branch: cherry-abc', result)
        self.assertIn('- aaa111a First commit', result)
        self.assertIn('- bbb222b Second one', result)


class TestGetHistory(unittest.TestCase):
    """Tests for get_history function."""

    def setUp(self):
        """Set up test fixtures."""
        fd, self.history_file = tempfile.mkstemp(suffix='.history')
        os.close(fd)
        os.unlink(self.history_file)  # Remove so we start fresh

    def tearDown(self):
        """Clean up test fixtures."""
        if os.path.exists(self.history_file):
            os.unlink(self.history_file)

    def test_get_history_empty(self):
        """Test get_history with no existing file."""
        commits = [
            control.CommitInfo('aaa111', 'aaa111a', 'First commit', 'Author 1'),
        ]
        content, commit_msg = control.get_history(
            self.history_file, 'us/next', commits, 'cherry-abc',
            'Conversation output')

        self.assertIn('us/next', content)
        self.assertIn('Branch: cherry-abc', content)
        self.assertIn('- aaa111a First commit', content)
        self.assertIn('### Conversation log', content)
        self.assertIn('Conversation output', content)
        self.assertIn('---', content)

        # Verify commit message
        self.assertIn('pickman: Record cherry-pick of 1 commits', commit_msg)
        self.assertIn('- aaa111a First commit', commit_msg)

        # Verify file was written
        file_content = tools.read_file(self.history_file, binary=False)
        self.assertEqual(file_content, content)

    def test_get_history_with_existing(self):
        """Test get_history appends to existing content."""
        # Create existing file
        tools.write_file(self.history_file,
                         'Previous history content\n', binary=False)

        commits = [
            control.CommitInfo('bbb222', 'bbb222b', 'New commit', 'Author 2'),
        ]
        content, commit_msg = control.get_history(
            self.history_file, 'us/next', commits, 'cherry-new',
            'New conversation')

        self.assertIn('Previous history content', content)
        self.assertIn('cherry-new', content)
        self.assertIn('New conversation', content)
        self.assertIn('- bbb222b New commit', commit_msg)

    def test_get_history_replaces_existing_branch(self):
        """Test get_history removes existing entry for same branch."""
        # Create existing file with an entry for cherry-abc
        existing = """## 2025-01-01: us/next

Branch: cherry-abc

Commits:
- aaa111a Old commit

### Conversation log
Old conversation

---

Other content
"""
        tools.write_file(self.history_file, existing, binary=False)

        commits = [
            control.CommitInfo('ccc333', 'ccc333c', 'Updated commit', 'Author'),
        ]
        content, _ = control.get_history(self.history_file, 'us/next', commits,
                                         'cherry-abc', 'New conversation')

        # Old entry should be removed
        self.assertNotIn('Old commit', content)
        self.assertNotIn('Old conversation', content)
        # New entry should be present
        self.assertIn('Updated commit', content)
        self.assertIn('New conversation', content)
        # Other content should be preserved
        self.assertIn('Other content', content)

    def test_get_history_multiple_commits(self):
        """Test get_history with multiple commits."""
        commits = [
            control.CommitInfo('aaa111', 'aaa111a', 'First commit', 'Author 1'),
            control.CommitInfo('bbb222', 'bbb222b', 'Second one', 'Author 2'),
            control.CommitInfo('ccc333', 'ccc333c', 'Third commit', 'Author 3'),
        ]
        content, commit_msg = control.get_history(
            self.history_file, 'us/next', commits, 'cherry-abc', 'Log')

        # Verify all commits in content
        self.assertIn('- aaa111a First commit', content)
        self.assertIn('- bbb222b Second one', content)
        self.assertIn('- ccc333c Third commit', content)

        # Verify commit message
        self.assertIn('pickman: Record cherry-pick of 3 commits', commit_msg)
        self.assertIn('- aaa111a First commit', commit_msg)
        self.assertIn('- bbb222b Second one', commit_msg)
        self.assertIn('- ccc333c Third commit', commit_msg)


class TestPrepareApply(unittest.TestCase):
    """Tests for prepare_apply function."""

    def setUp(self):
        """Set up test fixtures."""
        fd, self.db_path = tempfile.mkstemp(suffix='.db')
        os.close(fd)
        os.unlink(self.db_path)
        self.old_db_fname = control.DB_FNAME
        control.DB_FNAME = self.db_path
        database.Database.instances.clear()

    def tearDown(self):
        """Clean up test fixtures."""
        control.DB_FNAME = self.old_db_fname
        if os.path.exists(self.db_path):
            os.unlink(self.db_path)
        database.Database.instances.clear()
        command.TEST_RESULT = None

    def test_prepare_apply_error(self):
        """Test prepare_apply returns error code 1 on source not found."""
        with terminal.capture():
            dbs = database.Database(self.db_path)
            dbs.start()

            info, ret = control.prepare_apply(dbs, 'unknown', None)

            self.assertIsNone(info)
            self.assertEqual(ret, 1)
            dbs.close()

    def test_prepare_apply_no_commits(self):
        """Test prepare_apply returns code 0 when no commits."""
        with terminal.capture():
            dbs = database.Database(self.db_path)
            dbs.start()
            dbs.source_set('us/next', 'abc123')
            dbs.commit()

            command.TEST_RESULT = command.CommandResult(stdout='')

            info, ret = control.prepare_apply(dbs, 'us/next', None)

            self.assertIsNone(info)
            self.assertEqual(ret, 0)
            dbs.close()

    def test_prepare_apply_with_commits(self):
        """Test prepare_apply returns ApplyInfo with commits."""
        with terminal.capture():
            dbs = database.Database(self.db_path)
            dbs.start()
            dbs.source_set('us/next', 'abc123')
            dbs.commit()

            log_output = 'aaa111|aaa111a|Author 1|First commit|abc123\n'

            def mock_git(pipe_list):
                cmd = pipe_list[0] if pipe_list else []
                if 'log' in cmd:
                    return command.CommandResult(stdout=log_output)
                if 'rev-parse' in cmd:
                    return command.CommandResult(stdout='master')
                return command.CommandResult(stdout='')

            command.TEST_RESULT = mock_git

            info, ret = control.prepare_apply(dbs, 'us/next', None)

            self.assertIsNotNone(info)
            self.assertEqual(ret, 0)
            self.assertEqual(len(info.commits), 1)
            self.assertEqual(info.branch_name, 'cherry-aaa111a')
            self.assertEqual(info.original_branch, 'master')
            dbs.close()

    def test_prepare_apply_custom_branch(self):
        """Test prepare_apply uses custom branch name."""
        with terminal.capture():
            dbs = database.Database(self.db_path)
            dbs.start()
            dbs.source_set('us/next', 'abc123')
            dbs.commit()

            log_output = 'aaa111|aaa111a|Author 1|First commit|abc123\n'

            def mock_git(pipe_list):
                cmd = pipe_list[0] if pipe_list else []
                if 'log' in cmd:
                    return command.CommandResult(stdout=log_output)
                if 'rev-parse' in cmd:
                    return command.CommandResult(stdout='master')
                return command.CommandResult(stdout='')

            command.TEST_RESULT = mock_git

            info, _ = control.prepare_apply(dbs, 'us/next', 'my-branch')

            self.assertIsNotNone(info)
            self.assertEqual(info.branch_name, 'my-branch')
            dbs.close()

    def test_prepare_apply_deletes_existing_branch(self):
        """Test prepare_apply deletes a branch that already exists."""
        git_cmds = []

        with terminal.capture():
            dbs = database.Database(self.db_path)
            dbs.start()
            dbs.source_set('us/next', 'abc123')
            dbs.commit()

            log_output = 'aaa111|aaa111a|Author 1|First commit|abc123\n'

            def mock_git(pipe_list):
                cmd = pipe_list[0] if pipe_list else []
                git_cmds.append(cmd)
                if 'log' in cmd:
                    return command.CommandResult(stdout=log_output)
                if 'rev-parse' in cmd:
                    return command.CommandResult(stdout='master')
                if 'branch' in cmd and '--list' in cmd:
                    return command.CommandResult(stdout='cherry-aaa111a\n')
                return command.CommandResult(stdout='')

            command.TEST_RESULT = mock_git

            info, ret = control.prepare_apply(dbs, 'us/next', None)

            self.assertIsNotNone(info)
            self.assertEqual(ret, 0)
            # Check that branch -D was called
            self.assertTrue(
                any('branch' in c and '-D' in c for c in git_cmds))
            dbs.close()

    def test_prepare_apply_merge_found(self):
        """Test prepare_apply sets merge_found and advance_to."""
        with terminal.capture():
            dbs = database.Database(self.db_path)
            dbs.start()
            dbs.source_set('us/next', 'abc123')
            dbs.commit()

            merge_hash = 'ccc333ccc333ccc333'

            merge_info = control.NextCommitsInfo(
                commits=[
                    control.CommitInfo('aaa111', 'aaa111a', 'First commit',
                                       'Author 1'),
                    control.CommitInfo('bbb222', 'bbb222b', 'Second commit',
                                       'Author 2'),
                ],
                merge_found=True,
                advance_to=merge_hash,
            )

            def mock_git(pipe_list):
                cmd = pipe_list[0] if pipe_list else []
                if 'rev-parse' in cmd:
                    return command.CommandResult(stdout='master')
                return command.CommandResult(stdout='')

            with mock.patch.object(control, 'get_next_commits',
                                   return_value=(merge_info, None)):
                command.TEST_RESULT = mock_git
                info, ret = control.prepare_apply(dbs, 'us/next', None)

            self.assertIsNotNone(info)
            self.assertEqual(ret, 0)
            self.assertTrue(info.merge_found)
            self.assertEqual(info.advance_to, merge_hash)
            self.assertEqual(len(info.commits), 2)
            dbs.close()

    def test_prepare_apply_no_merge(self):
        """Test prepare_apply reports no merge found."""
        with terminal.capture():
            dbs = database.Database(self.db_path)
            dbs.start()
            dbs.source_set('us/next', 'abc123')
            dbs.commit()

            log_output = 'aaa111|aaa111a|Author 1|First commit|abc123\n'

            def mock_git(pipe_list):
                cmd = pipe_list[0] if pipe_list else []
                if 'log' in cmd:
                    return command.CommandResult(stdout=log_output)
                if 'rev-parse' in cmd:
                    return command.CommandResult(stdout='master')
                return command.CommandResult(stdout='')

            command.TEST_RESULT = mock_git

            info, ret = control.prepare_apply(dbs, 'us/next', None)

            self.assertIsNotNone(info)
            self.assertEqual(ret, 0)
            self.assertFalse(info.merge_found)
            dbs.close()


class TestExecuteApply(unittest.TestCase):
    """Tests for execute_apply function."""

    def setUp(self):
        """Set up test fixtures."""
        fd, self.db_path = tempfile.mkstemp(suffix='.db')
        os.close(fd)
        os.unlink(self.db_path)
        self.old_db_fname = control.DB_FNAME
        control.DB_FNAME = self.db_path
        database.Database.instances.clear()

        # The commits here are made up, so do not look at what they change
        for name, obj in (('find_unconfigured', control.extern),
                          ('keep_version', control)):
            patcher = mock.patch.object(obj, name, return_value=[])
            patcher.start()
            self.addCleanup(patcher.stop)

    def tearDown(self):
        """Clean up test fixtures."""
        control.DB_FNAME = self.old_db_fname
        if os.path.exists(self.db_path):
            os.unlink(self.db_path)
        database.Database.instances.clear()

    def test_execute_apply_success(self):
        """Test execute_apply with successful cherry-pick, not pushed"""
        tout.init(tout.INFO)
        with terminal.capture() as (stdout, _):
            dbs = database.Database(self.db_path)
            dbs.start()
            dbs.source_set('us/next', 'abc123')
            dbs.commit()

            commits = [control.CommitInfo('aaa111', 'aaa111a', 'Test commit',
                                          'Author')]
            args = argparse.Namespace(push=False)

            with mock.patch.object(control.agent, 'cherry_pick_commits',
                                   return_value=(True, 'conversation log')), \
                 mock.patch.object(control, '_has_unresolved_conflict',
                                   return_value=False):
                with mock.patch.object(control, 'run_git',
                                       return_value='abc123'):
                    ret, success, conv_log = control.execute_apply(
                        dbs, 'us/next', commits, 'cherry-branch', args,
                        'bbb222')

            self.assertEqual(ret, 0)
            self.assertTrue(success)
            self.assertEqual(conv_log, 'conversation log')

            # The commit is not applied until it is in a merge request, so
            # it stays pending and the source stays where it is
            commit_rec = dbs.commit_get('aaa111')
            self.assertIsNotNone(commit_rec)
            self.assertEqual(commit_rec[6], 'pending')  # status field
            self.assertEqual('abc123', dbs.source_get('us/next'))
            self.assertIn("stays where it is. Once the branch is in a merge "
                          "request, use 'pickman commit-source us/next "
                          "aaa111a' to move on", stdout.getvalue())
            dbs.close()

    def _start_db(self):
        """Create a database with a source set up"""
        dbs = database.Database(self.db_path)
        dbs.start()
        dbs.source_set('us/next', 'abc123')
        dbs.commit()
        return dbs

    def test_execute_apply_external_fails(self):
        """Test execute_apply when porting to an external project fails"""
        with terminal.capture():
            dbs = self._start_db()
            commits = [control.CommitInfo('ccc333', 'ccc333c',
                                          'binman: Change', 'Author')]
            args = argparse.Namespace(push=True)
            port = extern.PortResult(False, [], ['tools/binman'], False, {})
            with mock.patch.object(control.extern, 'port_commits',
                                   return_value=port), \
                 mock.patch.object(control.agent,
                                   'cherry_pick_commits') as mock_agent:
                ret, success, conv_log = control.execute_apply(
                    dbs, 'us/next', commits, 'cherry-c', args, 'ddd444')

            self.assertEqual((1, [], ''), (ret, success, conv_log))
            mock_agent.assert_not_called()
            self.assertEqual('conflict', dbs.commit_get('ccc333')[6])
            self.assertEqual('abc123', dbs.source_get('us/next'))
            dbs.close()

    def test_execute_apply_unconfigured(self):
        """Test execute_apply with a change to a tool which is not set up"""
        with terminal.capture() as (_, stderr):
            dbs = self._start_db()
            commits = [control.CommitInfo('ddd999', 'ddd999d',
                                          'buildman: Change', 'Author')]
            args = argparse.Namespace(push=True)
            with mock.patch.object(control.extern, 'find_unconfigured',
                                   return_value=['buildman']), \
                 mock.patch.object(control.extern,
                                   'port_commits') as mock_port, \
                 mock.patch.object(control.agent,
                                   'cherry_pick_commits') as mock_agent:
                ret, success, conv_log = control.execute_apply(
                    dbs, 'us/next', commits, 'cherry-d', args, 'eee000')

            # Nothing is recorded, so the commits are tried again once the
            # config file is fixed
            self.assertEqual((1, [], ''), (ret, success, conv_log))
            mock_port.assert_not_called()
            mock_agent.assert_not_called()
            self.assertIsNone(dbs.commit_get('ddd999'))
            self.assertEqual('abc123', dbs.source_get('us/next'))
            dbs.close()
        self.assertIn('has no [external:buildman] section', stderr.getvalue())

    def test_execute_apply_no_pr_access(self):
        """Test execute_apply when a pull request cannot be opened"""
        with terminal.capture() as (_, stderr):
            dbs = self._start_db()
            commits = [control.CommitInfo('fff111', 'fff111f',
                                          'binman: Change', 'Author')]
            problems = ['binman: No push']
            with mock.patch.object(control.extern, 'check_commits',
                                   return_value=problems) as check, \
                 mock.patch.object(control.extern,
                                   'port_commits') as mock_port:
                ret = control.execute_apply(
                    dbs, 'us/next', commits, 'cherry-f',
                    argparse.Namespace(push=True), 'aaa000')

                # Nothing is recorded, so the commits are tried again later
                self.assertEqual((1, [], ''), ret)
                check.assert_called_once_with(commits)
                mock_port.assert_not_called()
                self.assertIsNone(dbs.commit_get('fff111'))
                self.assertEqual('abc123', dbs.source_get('us/next'))

                # Without --push nothing is sent, so there is no check
                mock_port.return_value = extern.PortResult(
                    False, [], ['tools/binman'], False, {})
                control.execute_apply(dbs, 'us/next', commits, 'cherry-f',
                                      argparse.Namespace(push=False),
                                      'aaa000')
                check.assert_called_once()
                mock_port.assert_called_once()
            dbs.close()
        self.assertIn('binman: No push', stderr.getvalue())

    def test_execute_apply_external_only(self):
        """Test execute_apply when all changes are in external projects"""
        tout.init(tout.INFO)
        with terminal.capture() as (stdout, _):
            dbs = self._start_db()
            commits = [control.CommitInfo('eee555', 'eee555e',
                                          'binman: Change', 'Author')]
            args = argparse.Namespace(push=True)
            port = extern.PortResult(True, ['https://github.com/pr/1'],
                                     ['tools/binman'], False, {})
            with mock.patch.object(control.extern, 'port_commits',
                                   return_value=port), \
                 mock.patch.object(control.agent,
                                   'cherry_pick_commits') as mock_agent, \
                 mock.patch.object(control, 'push_mr') as mock_push:
                ret, success, conv_log = control.execute_apply(
                    dbs, 'us/next', commits, 'cherry-e', args, 'fff666')

            # There is nothing to cherry-pick and no MR, but the commits are
            # done and the source moves on
            self.assertEqual((0, [], ''), (ret, success, conv_log))
            mock_agent.assert_not_called()
            mock_push.assert_not_called()
            self.assertEqual('applied', dbs.commit_get('eee555')[6])
            self.assertEqual('fff666', dbs.source_get('us/next'))
            dbs.close()
        self.assertIn('All changes are in separate projects',
                      stdout.getvalue())

    def test_execute_apply_external_some(self):
        """Test execute_apply when some changes are in external projects"""
        with terminal.capture():
            dbs = self._start_db()
            commits = [control.CommitInfo('aaa777', 'aaa777a',
                                          'binman: Change and doc', 'Author')]
            args = argparse.Namespace(push=True)
            url = 'https://github.com/test/dtoc/pull/6'
            url2 = 'https://github.com/test/binman/pull/7'
            port = extern.PortResult(True, [url, url2],
                                     ['tools/binman', 'tools/dtoc'], True,
                                     {url2: ['dtoc']})
            with mock.patch.object(control.extern, 'port_commits',
                                   return_value=port), \
                 mock.patch.object(control.agent, 'cherry_pick_commits',
                                   return_value=(True, 'log')) as mock_agent, \
                 mock.patch.object(control, '_has_unresolved_conflict',
                                   return_value=False), \
                 mock.patch.object(control, 'run_git',
                                   return_value='cherry-s'), \
                 mock.patch.object(control, 'push_mr',
                                   return_value=MR_URL) as mock_push:
                ret, success, _ = control.execute_apply(
                    dbs, 'us/next', commits, 'cherry-s', args, 'bbb888')

            self.assertEqual((0, commits), (ret, success))
            self.assertEqual(['tools/binman', 'tools/dtoc'],
                             mock_agent.call_args[1]['external_paths'])

            # The binman pull request waits for a release of dtoc
            description = mock_push.call_args[0][3]
            self.assertIn(f'Changes to separate projects:\n- {url}\n'
                          f'- {url2} (draft: needs a release of dtoc with '
                          'these changes)\n', description)
            dbs.close()

    def test_execute_apply_failure(self):
        """Test execute_apply with failed cherry-pick."""
        with terminal.capture():
            dbs = database.Database(self.db_path)
            dbs.start()
            dbs.source_set('us/next', 'abc123')
            dbs.commit()

            commits = [control.CommitInfo('bbb222', 'bbb222b', 'Test commit',
                                          'Author')]
            args = argparse.Namespace(push=False)

            with mock.patch.object(control.agent, 'cherry_pick_commits',
                                   return_value=(False, 'error log')):
                ret, success, _ = control.execute_apply(
                    dbs, 'us/next', commits, 'cherry-branch', args)

            self.assertEqual(ret, 1)
            self.assertFalse(success)

            # Check commit status is conflict
            commit_rec = dbs.commit_get('bbb222')
            self.assertEqual(commit_rec[6], 'conflict')
            dbs.close()

    def test_execute_apply_with_push(self):
        """Test execute_apply with push enabled."""
        with terminal.capture():
            dbs = database.Database(self.db_path)
            dbs.start()
            dbs.source_set('us/next', 'abc123')
            dbs.commit()

            commits = [control.CommitInfo('ccc333', 'ccc333c', 'Test commit',
                                          'Author')]
            args = argparse.Namespace(push=True, remote='origin',
                                      target='main')

            with mock.patch.object(control.agent, 'cherry_pick_commits',
                                   return_value=(True, 'log')), \
                 mock.patch.object(control, '_has_unresolved_conflict',
                                   return_value=False):
                with mock.patch.object(control, 'run_git',
                                       return_value='abc123'):
                    with mock.patch.object(gitlab, 'push_and_create_mr',
                                           return_value=MR_URL):
                        ret, success, _ = control.execute_apply(
                            dbs, 'us/next', commits, 'cherry-branch', args,
                            'bbb222')

            self.assertEqual(ret, 0)
            self.assertTrue(success)

            # The commit is applied, linked to its merge request
            rec = dbs.commit_get('ccc333')
            self.assertEqual('applied', rec[6])
            mreq = dbs.mergereq_get(5)
            self.assertEqual(mreq[0], rec[3])
            self.assertEqual((dbs.source_get_id('us/next'), 'cherry-branch',
                              5, 'open', MR_URL), mreq[1:6])
            self.assertEqual('bbb222', dbs.source_get('us/next'))
            dbs.close()

    def _apply_missing(self, missing):
        """Apply three commits, with some of them not on the branch

        Args:
            missing (list of int): Indices of the commits not on the branch

        Returns:
            tuple:
                Database: Database instance
                list of CommitInfo: Commits in the set
                tuple: Result from execute_apply()
                Mock: Mock of push_mr()
                str: stderr output
        """
        dbs = self._start_db()
        commits = [control.CommitInfo(f'{c}' * 6, f'{c}' * 7, f'Commit {c}',
                                      'Author') for c in 'abc']
        args = argparse.Namespace(push=True, remote='origin', target='main')
        with mock.patch.object(control.agent, 'cherry_pick_commits',
                               return_value=(True, 'log')), \
             mock.patch.object(control, '_has_unresolved_conflict',
                               return_value=False), \
             mock.patch.object(control, 'run_git', return_value='abc123'), \
             mock.patch.object(control, 'find_missing',
                               return_value=[commits[i] for i in missing]), \
             mock.patch.object(control, 'split_note', return_value=''), \
             mock.patch.object(control, 'push_mr',
                               return_value=MR_URL) as mock_push, \
             terminal.capture() as (_, stderr):
            result = control.execute_apply(dbs, 'us/next', commits,
                                           'cherry-branch', args, 'bbb222')
        return dbs, commits, result, mock_push, stderr.getvalue()

    def test_execute_apply_stops_part_way(self):
        """Test execute_apply when the branch lacks some of the commits"""
        dbs, commits, result, mock_push, err = self._apply_missing([1, 2])
        self.assertEqual((0, commits[:1], 'log'), result)

        # Only the first commit is in the merge request; the others are
        # parked so that they are not lost
        self.assertEqual(['applied', 'conflict', 'conflict'],
                         [dbs.commit_get(c.hash)[6] for c in commits])
        self.assertEqual('bbb222', dbs.source_get('us/next'))
        _, _, title, desc = mock_push.call_args[0]
        self.assertEqual('[pickman] Commit a', title)
        self.assertIn('Commits:\n- aaaaaaa Commit a\n\n', desc)
        self.assertIn("### Not picked\n\nThese commits are not on the "
                      "branch, so they are parked as conflicts, for 'pickman "
                      "parked --retry' to take again:\n\n- `bbbbbbb` Commit "
                      "b\n- `ccccccc` Commit c\n", desc)
        self.assertIn('cherry-branch: 2 of the 3 commit(s) are not on the '
                      'branch, so are parked:\n  bbbbbbb Commit b\n  '
                      'ccccccc Commit c\n', err)
        dbs.close()

    def test_execute_apply_none_picked(self):
        """Test execute_apply when the branch has none of the commits"""
        dbs, commits, result, mock_push, err = self._apply_missing([0, 1, 2])
        self.assertEqual((1, [], 'log'), result)
        self.assertEqual(['conflict'] * 3,
                         [dbs.commit_get(c.hash)[6] for c in commits])
        self.assertEqual('abc123', dbs.source_get('us/next'))
        mock_push.assert_not_called()
        self.assertIn('cherry-branch: none of the commits is on the branch',
                      err)
        dbs.close()

    def test_execute_apply_many_missing(self):
        """Test that a long list of missing commits is cut short"""
        dbs = self._start_db()
        commits = [control.CommitInfo(f'{c}' * 6, f'{c}' * 7, f'Commit {c}',
                                      'Author') for c in 'abcdefgh']
        args = argparse.Namespace(push=False)
        with mock.patch.object(control.agent, 'cherry_pick_commits',
                               return_value=(True, 'log')), \
             mock.patch.object(control, '_has_unresolved_conflict',
                               return_value=False), \
             mock.patch.object(control, 'run_git', return_value='abc123'), \
             mock.patch.object(control, 'find_missing',
                               return_value=commits[1:]), \
             terminal.capture() as (_, stderr):
            ret, picked, _ = control.execute_apply(
                dbs, 'us/next', commits, 'cherry-branch', args, 'bbb222')
        self.assertEqual((0, commits[:1]), (ret, picked))
        self.assertIn('  fffffff Commit f\n  ... and 2 more\n',
                      stderr.getvalue())
        self.assertNotIn('ggggggg', stderr.getvalue())
        self.assertEqual('pending', dbs.commit_get('aaaaaa')[6])
        self.assertEqual('conflict', dbs.commit_get('hhhhhh')[6])
        dbs.close()

    def test_record_mr_existing(self):
        """Test linking commits to a merge request which is already known"""
        with terminal.capture():
            dbs = self._start_db()
            sid = dbs.source_get_id('us/next')
            for chash in ('a1', 'b2'):
                dbs.commit_add(chash, sid, chash, 'Author')
            control.record_mr(dbs, 'us/next', 'cherry-x', MR_URL, ['a1'])
            control.record_mr(dbs, 'us/next', 'cherry-x', MR_URL, ['b2'])
            mreq = dbs.mergereq_get(5)
            self.assertEqual(mreq[0], dbs.commit_get('a1')[3])
            self.assertEqual(mreq[0], dbs.commit_get('b2')[3])
            self.assertEqual(1, len(dbs.mergereq_get_by_source(sid)))

            # A URL with no merge-request number cannot be linked
            dbs.commit_add('c3', sid, 'c3', 'Author')
            control.record_mr(dbs, 'us/next', 'cherry-x', 'https://odd', ['c3'])
            self.assertEqual(('applied', None),
                             (dbs.commit_get('c3')[6], dbs.commit_get('c3')[3]))
            dbs.close()

    def test_execute_apply_push_fails(self):
        """Test execute_apply when MR creation fails."""
        with terminal.capture():
            dbs = database.Database(self.db_path)
            dbs.start()
            dbs.source_set('us/next', 'abc123')
            dbs.commit()

            commits = [control.CommitInfo('ddd444', 'ddd444d', 'Test commit',
                                          'Author')]
            args = argparse.Namespace(push=True, remote='origin',
                                      target='main')

            with mock.patch.object(control.agent, 'cherry_pick_commits',
                                   return_value=(True, 'log')), \
                 mock.patch.object(control, '_has_unresolved_conflict',
                                   return_value=False):
                with mock.patch.object(control, 'run_git',
                                       return_value='abc123'):
                    with mock.patch.object(gitlab, 'push_and_create_mr',
                                           return_value=None):
                        with terminal.capture() as (_, stderr):
                            ret, success, _ = control.execute_apply(
                                dbs, 'us/next', commits, 'cherry-branch',
                                args, 'bbb222')

            self.assertEqual(ret, 1)
            self.assertTrue(success)  # cherry-pick succeeded, MR failed

            # The commit is parked rather than lost, and the source moves
            # on, so that the agent does not run again each round
            rec = dbs.commit_get('ddd444')
            self.assertEqual(('unpushed', None), (rec[6], rec[3]))
            self.assertEqual('bbb222', dbs.source_get('us/next'))
            self.assertEqual(
                [(rec[0], 'ddd444', 'Test commit')],
                control.status_parked(dbs, dbs.source_get_id('us/next')))
            self.assertIn("cherry-branch: cannot push it or create its merge "
                          "request (see the error above), so its 1 commit(s) "
                          "are recorded as 'unpushed'; use 'pickman parked "
                          "us/next --retry' to try them again",
                          stderr.getvalue())
            dbs.close()

    def test_execute_apply_agent_aborted(self):
        """Test execute_apply when agent aborts and branch doesn't exist."""
        with terminal.capture():
            dbs = database.Database(self.db_path)
            dbs.start()
            dbs.source_set('us/next', 'abc123')
            dbs.commit()

            commits = [control.CommitInfo('fff666', 'fff666f', 'Test commit',
                                          'Author')]
            args = argparse.Namespace(push=False)

            # Agent reports success but branch doesn't exist (agent aborted)
            with mock.patch.object(control.agent, 'cherry_pick_commits',
                                   return_value=(True, 'aborted log')):
                with mock.patch.object(control, 'run_git',
                                       side_effect=Exception('not found')):
                    ret, success, _ = control.execute_apply(
                        dbs, 'us/next', commits, 'cherry-branch', args)

            # Should detect failure since branch doesn't exist
            self.assertEqual(ret, 1)
            self.assertFalse(success)

            # Check commit status is conflict (not applied)
            commit_rec = dbs.commit_get('fff666')
            self.assertEqual(commit_rec[6], 'conflict')
            dbs.close()

    def test_execute_apply_already_applied(self):
        """Test execute_apply when agent detects commits already applied."""
        with terminal.capture():
            dbs = database.Database(self.db_path)
            dbs.start()
            dbs.source_set('us/next', 'abc123')
            dbs.commit()

            commits = [control.CommitInfo('ggg777', 'ggg777g', 'Test commit',
                                          'Author'),
                       control.CommitInfo('hhh888', 'hhh888h', 'Merge commit',
                                          'Author')]
            args = argparse.Namespace(push=False)

            # Agent returns success but leaves signal file
            with mock.patch.object(control.agent, 'cherry_pick_commits',
                                   return_value=(True, 'already applied log')):
                with mock.patch.object(control.agent, 'read_signal_file',
                                       return_value=(agent.SIGNAL_APPLIED,
                                                     'hhh888')):
                    ret, success, _ = control.execute_apply(
                        dbs, 'us/next', commits, 'cherry-branch', args)

            # Should return success (skip MR created), but success=False
            self.assertEqual(ret, 0)
            self.assertFalse(success)

            # Check commits are marked as skipped
            commit_rec = dbs.commit_get('ggg777')
            self.assertEqual(commit_rec[6], 'skipped')
            commit_rec = dbs.commit_get('hhh888')
            self.assertEqual(commit_rec[6], 'skipped')

            # Check source was updated
            source_commit = dbs.source_get('us/next')
            self.assertEqual(source_commit, 'hhh888')
            dbs.close()


class TestRunAgentCollect(unittest.TestCase):
    """Tests for run_agent_collect function."""

    def test_success(self):
        """Test successful agent run collects text blocks."""
        block1 = mock.MagicMock()
        block1.text = 'hello'
        block2 = mock.MagicMock()
        block2.text = 'world'
        msg = mock.MagicMock()
        msg.content = [block1, block2]

        async def fake_query(**kwargs):
            yield msg

        with mock.patch('u_boot_pylib.claude.query', fake_query,
                        create=True):
            with terminal.capture():
                opts = mock.MagicMock()
                success, log = asyncio.run(
                    agent.run_agent_collect('prompt', opts))

        self.assertTrue(success)
        self.assertEqual(log, 'hello\n\nworld')

    def test_failure(self):
        """Test agent failure returns False with partial log."""
        block = mock.MagicMock()
        block.text = 'partial'
        msg = mock.MagicMock()
        msg.content = [block]

        async def fake_query(**kwargs):
            yield msg
            raise RuntimeError('agent crashed')

        with mock.patch('u_boot_pylib.claude.query', fake_query,
                        create=True):
            with terminal.capture():
                opts = mock.MagicMock()
                success, log = asyncio.run(
                    agent.run_agent_collect('prompt', opts))

        self.assertFalse(success)
        self.assertEqual(log, 'partial')

    def test_no_content(self):
        """Test messages without content are skipped."""
        msg = mock.MagicMock(spec=[])

        async def fake_query(**kwargs):
            yield msg

        with mock.patch('u_boot_pylib.claude.query', fake_query,
                        create=True):
            with terminal.capture():
                opts = mock.MagicMock()
                success, log = asyncio.run(
                    agent.run_agent_collect('prompt', opts))

        self.assertTrue(success)
        self.assertEqual(log, '')


class TestSignalFile(unittest.TestCase):
    """Tests for signal file handling."""

    def setUp(self):
        """Set up test fixtures."""
        self.test_dir = tempfile.mkdtemp()
        self.signal_path = os.path.join(self.test_dir, agent.SIGNAL_FILE)

    def tearDown(self):
        """Clean up test fixtures."""
        if os.path.exists(self.signal_path):
            os.unlink(self.signal_path)
        os.rmdir(self.test_dir)

    def test_read_signal_file_not_exists(self):
        """Test read_signal_file when file doesn't exist."""
        status, commit = agent.read_signal_file(self.test_dir)
        self.assertIsNone(status)
        self.assertIsNone(commit)

    def test_read_signal_file_already_applied(self):
        """Test read_signal_file with already_applied status."""
        tools.write_file(self.signal_path,
                         'already_applied\nabc123def456\n', binary=False)

        status, commit = agent.read_signal_file(self.test_dir)
        self.assertEqual(status, 'already_applied')
        self.assertEqual(commit, 'abc123def456')

        # File should be removed after reading
        self.assertFalse(os.path.exists(self.signal_path))

    def test_read_signal_file_status_only(self):
        """Test read_signal_file with only status line."""
        tools.write_file(self.signal_path, 'conflict\n', binary=False)

        status, commit = agent.read_signal_file(self.test_dir)
        self.assertEqual(status, 'conflict')
        self.assertIsNone(commit)

        self.assertFalse(os.path.exists(self.signal_path))


class TestGetNextCommitsEmptyLine(unittest.TestCase):
    """Tests for get_next_commits with empty lines."""

    def setUp(self):
        """Set up test fixtures."""
        fd, self.db_path = tempfile.mkstemp(suffix='.db')
        os.close(fd)
        os.unlink(self.db_path)
        self.old_db_fname = control.DB_FNAME
        control.DB_FNAME = self.db_path
        database.Database.instances.clear()

    def tearDown(self):
        """Clean up test fixtures."""
        control.DB_FNAME = self.old_db_fname
        if os.path.exists(self.db_path):
            os.unlink(self.db_path)
        database.Database.instances.clear()
        command.TEST_RESULT = None

    def test_get_next_commits_with_empty_lines(self):
        """Test get_next_commits handles empty lines in output."""
        with terminal.capture():
            dbs = database.Database(self.db_path)
            dbs.start()
            dbs.source_set('us/next', 'abc123')
            dbs.commit()

            # Log output with empty lines
            log_output = (
                'aaa111|aaa111a|Author 1|First commit|abc123\n'
                '\n'  # Empty line
                'bbb222|bbb222b|Author 2|Second commit|aaa111\n'
                '\n'  # Another empty line
            )
            command.TEST_RESULT = command.CommandResult(stdout=log_output)

            info, err = control.get_next_commits(dbs, 'us/next')
            self.assertIsNone(err)
            self.assertFalse(info.merge_found)
            self.assertEqual(len(info.commits), 2)
            dbs.close()

    def test_get_next_commits_skips_db_commits(self):
        """Test get_next_commits skips commits already in database."""
        with terminal.capture():
            dbs = database.Database(self.db_path)
            dbs.start()
            dbs.source_set('us/next', 'abc123')

            # Add first commit to database (simulating pending MR)
            source_id = dbs.source_get_id('us/next')
            dbs.commit_add('aaa111', source_id, 'First commit', 'Author 1',
                           status='pending')
            dbs.commit()

            # Log output with two commits, first already in DB
            log_output = (
                'aaa111|aaa111a|Author 1|First commit|abc123\n'
                'bbb222|bbb222b|Author 2|Second commit|aaa111\n'
            )
            command.TEST_RESULT = command.CommandResult(stdout=log_output)

            info, err = control.get_next_commits(dbs, 'us/next')
            self.assertIsNone(err)
            self.assertFalse(info.merge_found)
            # Only second commit should be returned (first is in DB)
            self.assertEqual(len(info.commits), 1)
            self.assertEqual(info.commits[0].chash, 'bbb222b')
            dbs.close()

    def test_get_next_commits_all_in_db(self):
        """Test get_next_commits returns empty when all commits in database."""
        with terminal.capture():
            dbs = database.Database(self.db_path)
            dbs.start()
            dbs.source_set('us/next', 'abc123')

            # Add both commits to database
            source_id = dbs.source_get_id('us/next')
            dbs.commit_add('aaa111', source_id, 'First commit', 'Author 1',
                           status='pending')
            dbs.commit_add('bbb222', source_id, 'Second commit', 'Author 2',
                           status='pending')
            dbs.commit()

            # Log output with two commits, both in DB
            log_output = (
                'aaa111|aaa111a|Author 1|First commit|abc123\n'
                'bbb222|bbb222b|Author 2|Second commit|aaa111\n'
            )
            command.TEST_RESULT = command.CommandResult(stdout=log_output)

            info, err = control.get_next_commits(dbs, 'us/next')
            self.assertIsNone(err)
            self.assertFalse(info.merge_found)
            # No commits should be returned (all in DB)
            self.assertEqual(len(info.commits), 0)
            dbs.close()

    def test_get_next_commits_skips_processed_merge(self):
        """Test get_next_commits skips merge with all commits in database."""
        with terminal.capture():
            dbs = database.Database(self.db_path)
            dbs.start()
            dbs.source_set('us/next', 'abc123')

            # Add commits from first merge to database (simulating pending MR)
            source_id = dbs.source_get_id('us/next')
            dbs.commit_add('aaa111', source_id, 'First commit', 'Author 1',
                           status='pending')
            dbs.commit_add('merge1', source_id, 'Merge branch', 'Author 2',
                           status='pending')
            dbs.commit()

            # First-parent log shows two merges
            fp_log = (
                'aaa111|aaa111a|Author 1|First commit|abc123\n'
                'merge1|merge1m|Author 2|Merge branch|aaa111 side1\n'
                'ccc333|ccc333c|Author 3|Third commit|merge1\n'
                'merge2|merge2m|Author 4|Second merge|ccc333 side2\n'
            )

            # When asked for first merge's commits (all in DB)
            merge1_log = (
                'aaa111|aaa111a|Author 1|First commit|abc123\n'
                'merge1|merge1m|Author 2|Merge branch|aaa111 side1\n'
            )

            # When asked for second merge's commits (not in DB)
            merge2_log = (
                'ccc333|ccc333c|Author 3|Third commit|merge1\n'
                'merge2|merge2m|Author 4|Second merge|ccc333 side2\n'
            )

            def mock_git(pipe_list):
                cmd = pipe_list[0] if pipe_list else []
                if '--first-parent' in cmd and '--merges' in cmd:
                    # detect_sub_merges: no sub-merges
                    return command.CommandResult(stdout='')
                if '--first-parent' in cmd:
                    return command.CommandResult(stdout=fp_log)
                if 'rev-parse' in cmd:
                    # detect_sub_merges: return parents for merges
                    return command.CommandResult(stdout='aaa111\nside1\n')
                # Determine which merge range by checking the cmd args
                cmd_str = ' '.join(cmd)
                if 'merge1' in cmd_str and 'abc123' in cmd_str:
                    return command.CommandResult(stdout=merge1_log)
                if 'merge2' in cmd_str and 'merge1' in cmd_str:
                    return command.CommandResult(stdout=merge2_log)
                return command.CommandResult(stdout=merge2_log)

            command.TEST_RESULT = mock_git

            info, err = control.get_next_commits(dbs, 'us/next')
            self.assertIsNone(err)
            self.assertTrue(info.merge_found)
            # Should return commits from second merge (first was skipped)
            self.assertEqual(len(info.commits), 2)
            self.assertEqual(info.commits[0].chash, 'ccc333c')
            self.assertEqual(info.commits[1].chash, 'merge2m')
            dbs.close()


class TestDetectSubMerges(unittest.TestCase):
    """Tests for detect_sub_merges function."""

    def tearDown(self):
        """Clean up test fixtures."""
        command.TEST_RESULT = None

    def test_not_a_merge(self):
        """Test detect_sub_merges returns empty for non-merge commit."""
        # Single parent means not a merge
        command.TEST_RESULT = command.CommandResult(stdout='abc123\n')
        result = control.detect_sub_merges('abc123')
        self.assertEqual(result, [])

    def test_no_sub_merges(self):
        """Test detect_sub_merges returns empty when no sub-merges exist."""
        call_count = [0]

        def mock_git(pipe_list):  # pylint: disable=unused-argument
            call_count[0] += 1
            if call_count[0] == 1:
                # rev-parse ^@ returns two parents (it's a merge)
                return command.CommandResult(stdout='parent1\nparent2\n')
            # log --merges returns empty (no sub-merges)
            return command.CommandResult(stdout='')

        command.TEST_RESULT = mock_git
        result = control.detect_sub_merges('merge123')
        self.assertEqual(result, [])

    def test_found_sub_merges(self):
        """Test detect_sub_merges finds sub-merges."""
        call_count = [0]

        def mock_git(pipe_list):  # pylint: disable=unused-argument
            call_count[0] += 1
            if call_count[0] == 1:
                # rev-parse ^@ returns two parents
                return command.CommandResult(stdout='parent1\nparent2\n')
            # log --merges returns sub-merge hashes
            return command.CommandResult(
                stdout='sub_merge1\nsub_merge2\nsub_merge3\n')

        command.TEST_RESULT = mock_git
        result = control.detect_sub_merges('mega_merge')
        self.assertEqual(result, ['sub_merge1', 'sub_merge2', 'sub_merge3'])

    def test_error_handling(self):
        """Test detect_sub_merges returns empty on git error."""
        def mock_git_fail(**_kwargs):
            raise command.CommandExc('git error', command.CommandResult())

        command.TEST_RESULT = mock_git_fail
        result = control.detect_sub_merges('bad_hash')
        self.assertEqual(result, [])


class TestDecomposeMegaMerge(unittest.TestCase):
    """Tests for decompose_mega_merge function."""

    def setUp(self):
        """Set up test fixtures."""
        fd, self.db_path = tempfile.mkstemp(suffix='.db')
        os.close(fd)
        os.unlink(self.db_path)
        database.Database.instances.clear()

    def tearDown(self):
        """Clean up test fixtures."""
        if os.path.exists(self.db_path):
            os.unlink(self.db_path)
        database.Database.instances.clear()
        command.TEST_RESULT = None

    def test_first_batch_mainline(self):
        """Test decompose returns mainline commits first."""
        with terminal.capture():
            dbs = database.Database(self.db_path)
            dbs.start()
            dbs.source_set('us/next', 'base')
            dbs.commit()

            call_count = [0]

            def mock_git(pipe_list):  # pylint: disable=unused-argument
                call_count[0] += 1
                if call_count[0] == 1:
                    # rev-parse ^@ for mega-merge parents
                    return command.CommandResult(
                        stdout='first_parent\nsecond_parent\n')
                if call_count[0] == 2:
                    # log -1 for mega-merge subject/author (pre-add)
                    return command.CommandResult(
                        stdout='Mega merge subject|Author\n')
                if call_count[0] == 3:
                    # Mainline commits (prev..first_parent)
                    return command.CommandResult(
                        stdout='aaa|aaa1|A|Mainline commit|base\n')
                return command.CommandResult(stdout='')

            command.TEST_RESULT = mock_git

            commits, advance_to = control.decompose_mega_merge(
                dbs, 'base', 'mega_hash', ['sub1', 'sub2'])

            self.assertEqual(len(commits), 1)
            self.assertEqual(commits[0].chash, 'aaa1')
            self.assertEqual(advance_to, 'first_parent')
            dbs.close()

    def test_sub_merge_batch(self):
        """Test decompose returns sub-merge batch when mainline is done."""
        with terminal.capture():
            dbs = database.Database(self.db_path)
            dbs.start()
            dbs.source_set('us/next', 'base')
            dbs.commit()

            call_count = [0]

            def mock_git(pipe_list):  # pylint: disable=unused-argument
                call_count[0] += 1
                if call_count[0] == 1:
                    # rev-parse ^@ for mega-merge parents
                    return command.CommandResult(
                        stdout='first_parent\nsecond_parent\n')
                if call_count[0] == 2:
                    # log -1 for mega-merge subject/author
                    return command.CommandResult(
                        stdout='Mega merge|Author\n')
                if call_count[0] == 3:
                    # Mainline commits - empty (already processed)
                    return command.CommandResult(stdout='')
                if call_count[0] == 4:
                    # Sub-merge 1 commits
                    return command.CommandResult(
                        stdout='bbb|bbb1|B|Sub commit 1|first_parent\n'
                               'ccc|ccc1|C|Sub commit 2|bbb\n')
                return command.CommandResult(stdout='')

            command.TEST_RESULT = mock_git

            commits, advance_to = control.decompose_mega_merge(
                dbs, 'base', 'mega_hash', ['sub1', 'sub2'])

            self.assertEqual(len(commits), 2)
            self.assertEqual(commits[0].chash, 'bbb1')
            self.assertIsNone(advance_to)
            dbs.close()

    def test_skips_processed_sub_merge(self):
        """Test decompose skips sub-merges already in database."""
        with terminal.capture():
            dbs = database.Database(self.db_path)
            dbs.start()
            dbs.source_set('us/next', 'base')
            dbs.commit()

            # Add sub-merge 1 commits to database
            source_id = dbs.source_get_id('us/next')
            dbs.commit_add('bbb', source_id, 'Sub commit 1', 'B',
                           status='applied')
            dbs.commit()

            call_count = [0]

            def mock_git(pipe_list):  # pylint: disable=unused-argument
                call_count[0] += 1
                if call_count[0] == 1:
                    return command.CommandResult(
                        stdout='first_parent\nsecond_parent\n')
                if call_count[0] == 2:
                    return command.CommandResult(
                        stdout='Mega merge|Author\n')
                if call_count[0] == 3:
                    # Mainline - empty
                    return command.CommandResult(stdout='')
                if call_count[0] == 4:
                    # Sub-merge 1 commits (already in DB)
                    return command.CommandResult(
                        stdout='bbb|bbb1|B|Sub commit 1|first_parent\n')
                if call_count[0] == 5:
                    # Sub-merge 2 commits (not in DB)
                    return command.CommandResult(
                        stdout='ddd|ddd1|D|Sub commit 3|sub1\n')
                return command.CommandResult(stdout='')

            command.TEST_RESULT = mock_git

            commits, advance_to = control.decompose_mega_merge(
                dbs, 'base', 'mega_hash', ['sub1', 'sub2'])

            self.assertEqual(len(commits), 1)
            self.assertEqual(commits[0].chash, 'ddd1')
            self.assertIsNone(advance_to)
            dbs.close()

    def test_all_done(self):
        """Test decompose returns empty when all sub-merges are processed."""
        with terminal.capture():
            dbs = database.Database(self.db_path)
            dbs.start()
            dbs.source_set('us/next', 'base')
            dbs.commit()

            # Add all commits to database
            source_id = dbs.source_get_id('us/next')
            dbs.commit_add('bbb', source_id, 'Sub commit 1', 'B',
                           status='applied')
            dbs.commit_add('ddd', source_id, 'Sub commit 2', 'D',
                           status='applied')
            dbs.commit()

            call_count = [0]

            def mock_git(pipe_list):  # pylint: disable=too-many-return-statements,unused-argument
                call_count[0] += 1
                if call_count[0] == 1:
                    return command.CommandResult(
                        stdout='first_parent\nsecond_parent\n')
                if call_count[0] == 2:
                    return command.CommandResult(
                        stdout='Mega merge|Author\n')
                if call_count[0] == 3:
                    # Mainline - empty
                    return command.CommandResult(stdout='')
                if call_count[0] == 4:
                    # Sub-merge 1
                    return command.CommandResult(
                        stdout='bbb|bbb1|B|Sub commit 1|first_parent\n')
                if call_count[0] == 5:
                    # Sub-merge 2
                    return command.CommandResult(
                        stdout='ddd|ddd1|D|Sub commit 2|sub1\n')
                if call_count[0] == 6:
                    # Remainder - empty
                    return command.CommandResult(stdout='')
                return command.CommandResult(stdout='')

            command.TEST_RESULT = mock_git

            commits, advance_to = control.decompose_mega_merge(
                dbs, 'base', 'mega_hash', ['sub1', 'sub2'])

            self.assertEqual(len(commits), 0)
            self.assertIsNone(advance_to)
            dbs.close()


class TestGetNextCommitsMegaMerge(unittest.TestCase):
    """Tests for get_next_commits with mega-merges."""

    def setUp(self):
        """Set up test fixtures."""
        fd, self.db_path = tempfile.mkstemp(suffix='.db')
        os.close(fd)
        os.unlink(self.db_path)
        database.Database.instances.clear()

    def tearDown(self):
        """Clean up test fixtures."""
        if os.path.exists(self.db_path):
            os.unlink(self.db_path)
        database.Database.instances.clear()
        command.TEST_RESULT = None

    def test_returns_sub_batch(self):
        """Test get_next_commits returns sub-merge batch for mega-merge."""
        with terminal.capture():
            dbs = database.Database(self.db_path)
            dbs.start()
            dbs.source_set('us/next', 'base')
            dbs.commit()

            call_count = [0]

            def mock_git(pipe_list):  # pylint: disable=too-many-return-statements,unused-argument
                call_count[0] += 1
                if call_count[0] == 1:
                    # First-parent log shows one mega-merge
                    return command.CommandResult(
                        stdout='mega|mega1|A|Merge branch next|'
                               'base second_parent\n')
                if call_count[0] == 2:
                    # Subtree check: log -1 --format=%s
                    return command.CommandResult(
                        stdout='Merge branch next')
                if call_count[0] == 3:
                    # detect_sub_merges: rev-parse ^@
                    return command.CommandResult(
                        stdout='base\nsecond_parent\n')
                if call_count[0] == 4:
                    # detect_sub_merges: log --merges (found sub-merges)
                    return command.CommandResult(stdout='sub1\n')
                if call_count[0] == 5:
                    # decompose: rev-parse ^@ for mega-merge
                    return command.CommandResult(
                        stdout='base\nsecond_parent\n')
                if call_count[0] == 6:
                    # decompose: log -1 for mega-merge info
                    return command.CommandResult(
                        stdout='Mega merge|Author\n')
                if call_count[0] == 7:
                    # decompose: mainline commits (empty)
                    return command.CommandResult(stdout='')
                if call_count[0] == 8:
                    # decompose: sub-merge 1 commits
                    return command.CommandResult(
                        stdout='aaa|aaa1|A|Sub commit|base\n')
                return command.CommandResult(stdout='')

            command.TEST_RESULT = mock_git

            info, err = control.get_next_commits(dbs, 'us/next')

            self.assertIsNone(err)
            self.assertTrue(info.merge_found)
            self.assertEqual(len(info.commits), 1)
            self.assertEqual(info.commits[0].chash, 'aaa1')
            # Sub-merge batch: advance_to should be None
            self.assertIsNone(info.advance_to)
            dbs.close()

    def test_all_done_advances_past(self):
        """Test get_next_commits advances past fully-processed mega-merge."""
        with terminal.capture():
            dbs = database.Database(self.db_path)
            dbs.start()
            dbs.source_set('us/next', 'base')
            dbs.commit()

            # Add all sub-merge commits to database
            source_id = dbs.source_get_id('us/next')
            dbs.commit_add('aaa', source_id, 'Sub commit', 'A',
                           status='applied')
            dbs.commit()

            call_count = [0]

            def mock_git(pipe_list):  # pylint: disable=too-many-return-statements,unused-argument
                call_count[0] += 1
                if call_count[0] == 1:
                    # First-parent log shows mega-merge
                    return command.CommandResult(
                        stdout='mega|mega1|A|Merge branch next|'
                               'base second_parent\n')
                if call_count[0] == 2:
                    # Subtree check: log -1 --format=%s
                    return command.CommandResult(
                        stdout='Merge branch next')
                if call_count[0] == 3:
                    # detect_sub_merges: rev-parse ^@
                    return command.CommandResult(
                        stdout='base\nsecond_parent\n')
                if call_count[0] == 4:
                    # detect_sub_merges: log --merges
                    return command.CommandResult(stdout='sub1\n')
                if call_count[0] == 5:
                    # decompose: rev-parse ^@
                    return command.CommandResult(
                        stdout='base\nsecond_parent\n')
                if call_count[0] == 6:
                    # decompose: log -1 for mega-merge info
                    return command.CommandResult(
                        stdout='Mega merge|Author\n')
                if call_count[0] == 7:
                    # decompose: mainline (empty)
                    return command.CommandResult(stdout='')
                if call_count[0] == 8:
                    # decompose: sub-merge 1 (in DB)
                    return command.CommandResult(
                        stdout='aaa|aaa1|A|Sub commit|base\n')
                if call_count[0] == 9:
                    # decompose: remainder (empty)
                    return command.CommandResult(stdout='')
                if call_count[0] == 10:
                    # Remaining commits after mega-merge (empty)
                    return command.CommandResult(stdout='')
                return command.CommandResult(stdout='')

            command.TEST_RESULT = mock_git

            info, err = control.get_next_commits(dbs, 'us/next')

            self.assertIsNone(err)
            self.assertFalse(info.merge_found)
            self.assertEqual(len(info.commits), 0)
            # Should advance past the mega-merge
            self.assertEqual(info.advance_to, 'mega')
            dbs.close()

    def test_normal_merge_returns_advance_to(self):
        """Test get_next_commits returns advance_to for normal merges."""
        with terminal.capture():
            dbs = database.Database(self.db_path)
            dbs.start()
            dbs.source_set('us/next', 'base')
            dbs.commit()

            call_count = [0]

            def mock_git(pipe_list):  # pylint: disable=unused-argument
                call_count[0] += 1
                if call_count[0] == 1:
                    # First-parent log shows a normal merge
                    return command.CommandResult(
                        stdout='merge1|m1|A|Merge branch feat|'
                               'base side1\n')
                if call_count[0] == 2:
                    # Subtree check: log -1 --format=%s
                    return command.CommandResult(
                        stdout='Merge branch feat')
                if call_count[0] == 3:
                    # detect_sub_merges: rev-parse ^@
                    return command.CommandResult(
                        stdout='base\nside1\n')
                if call_count[0] == 4:
                    # detect_sub_merges: log --merges (no sub-merges)
                    return command.CommandResult(stdout='')
                if call_count[0] == 5:
                    # Commits for this merge
                    return command.CommandResult(
                        stdout='aaa|aaa1|A|Commit 1|base\n'
                               'merge1|m1|A|Merge branch feat|'
                               'base side1\n')
                return command.CommandResult(stdout='')

            command.TEST_RESULT = mock_git

            info, err = control.get_next_commits(dbs, 'us/next')

            self.assertIsNone(err)
            self.assertTrue(info.merge_found)
            self.assertEqual(len(info.commits), 2)
            # Normal merge: advance_to is the merge hash
            self.assertEqual(info.advance_to, 'merge1')
            dbs.close()


def _subject_only(subject):
    """Make a git mock which gives a subject and no commits

    Args:
        subject (str): Subject to return from 'git log -1'

    Returns:
        function: Mock for command.TEST_RESULT
    """
    def mock_git(pipe_list):
        if '-1' in pipe_list[0]:
            return command.CommandResult(stdout=subject)
        return command.CommandResult(stdout='')
    return mock_git


class TestSubtreeMergeDetection(unittest.TestCase):
    """Tests for subtree merge detection in find_unprocessed_commits."""

    def setUp(self):
        """Set up test fixtures."""
        fd, self.db_path = tempfile.mkstemp(suffix='.db')
        os.close(fd)
        os.unlink(self.db_path)
        database.Database.instances.clear()

    def tearDown(self):
        """Clean up test fixtures."""
        if os.path.exists(self.db_path):
            os.unlink(self.db_path)
        database.Database.instances.clear()
        command.TEST_RESULT = None

    def test_detects_dts_subtree_merge(self):
        """Test find_unprocessed_commits detects dts/upstream subtree merge."""
        with terminal.capture():
            dbs = database.Database(self.db_path)
            dbs.start()
            dbs.source_set('us/next', 'base')
            dbs.commit()

            command.TEST_RESULT = _subject_only(
                "Subtree merge tag 'v6.15-dts' of "
                       "https://example.com/dts.git into dts/upstream")

            info = control.find_unprocessed_commits(
                dbs, 'base', 'us/next', ['merge1'])

            self.assertTrue(info.merge_found)
            self.assertEqual(info.commits, [])
            self.assertEqual(info.advance_to, 'merge1')
            self.assertEqual(info.subtree_update, ('dts', 'v6.15-dts'))
            dbs.close()

    def test_detects_mbedtls_subtree_merge(self):
        """Test find_unprocessed_commits detects mbedtls subtree merge."""
        with terminal.capture():
            dbs = database.Database(self.db_path)
            dbs.start()
            dbs.source_set('us/next', 'base')
            dbs.commit()

            command.TEST_RESULT = _subject_only(
                "Subtree merge tag 'v3.6.2' of "
                       "https://example.com/mbedtls.git into "
                       "lib/mbedtls/external/mbedtls")

            info = control.find_unprocessed_commits(
                dbs, 'base', 'us/next', ['merge1'])

            self.assertEqual(info.subtree_update,
                             ('mbedtls', 'v3.6.2'))
            dbs.close()

    def test_detects_lwip_subtree_merge(self):
        """Test find_unprocessed_commits detects lwip subtree merge."""
        with terminal.capture():
            dbs = database.Database(self.db_path)
            dbs.start()
            dbs.source_set('us/next', 'base')
            dbs.commit()

            command.TEST_RESULT = _subject_only(
                "Subtree merge tag 'STABLE-2_2_0' of "
                       "https://example.com/lwip.git into lib/lwip/lwip")

            info = control.find_unprocessed_commits(
                dbs, 'base', 'us/next', ['merge1'])

            self.assertEqual(info.subtree_update,
                             ('lwip', 'STABLE-2_2_0'))
            dbs.close()

    def test_skips_unknown_subtree_path(self):
        """Test find_unprocessed_commits skips unknown subtree paths."""
        with terminal.capture():
            dbs = database.Database(self.db_path)
            dbs.start()
            dbs.source_set('us/next', 'base')
            dbs.commit()

            outputs = [
                # Subject for merge1: unknown subtree
                "Subtree merge tag 'v1.0' of https://x.com/x.git into "
                'lib/unknown',
                # No mainline commits before merge1
                '',
                # Subject for merge2: not a subtree merge
                'Normal merge commit',
                # detect_sub_merges: rev-parse ^@
                'merge1\nside1\n',
                # detect_sub_merges: log --merges (no sub-merges)
                '',
                # Commits for merge2
                'aaa|aaa1|A|Commit 1|merge1\n',
            ]

            def mock_git(pipe_list):  # pylint: disable=unused-argument
                return command.CommandResult(
                    stdout=outputs.pop(0) if outputs else '')

            command.TEST_RESULT = mock_git

            info = control.find_unprocessed_commits(
                dbs, 'base', 'us/next', ['merge1', 'merge2'])

            # Should have skipped merge1 and found commits in merge2
            self.assertIsNone(info.subtree_update)
            self.assertTrue(info.merge_found)
            self.assertEqual(len(info.commits), 1)
            self.assertEqual(info.commits[0].chash, 'aaa1')
            dbs.close()

    def test_subtree_merge_via_get_next_commits(self):
        """Test get_next_commits returns subtree_update for subtree merge."""
        with terminal.capture():
            dbs = database.Database(self.db_path)
            dbs.start()
            dbs.source_set('us/next', 'base')
            dbs.commit()

            call_count = [0]

            def mock_git(pipe_list):  # pylint: disable=unused-argument
                call_count[0] += 1
                if call_count[0] == 1:
                    # First-parent log shows one merge
                    return command.CommandResult(
                        stdout='merge1|m1|A|Subtree merge tag '
                               "'v6.15-dts' of https://x.com/dts.git"
                               ' into dts/upstream|base second\n')
                if call_count[0] == 2:
                    # find_unprocessed: log -1 --format=%s for merge1
                    return command.CommandResult(
                        stdout="Subtree merge tag 'v6.15-dts' of "
                               "https://x.com/dts.git into "
                               "dts/upstream")
                return command.CommandResult(stdout='')

            command.TEST_RESULT = mock_git

            info, err = control.get_next_commits(dbs, 'us/next')

            self.assertIsNone(err)
            self.assertEqual(info.subtree_update, ('dts', 'v6.15-dts'))
            self.assertEqual(info.advance_to, 'merge1')
            self.assertEqual(info.commits, [])
            dbs.close()

    def test_mainline_before_subtree(self):
        """Test that mainline commits before a subtree merge are taken"""
        test_dir = tempfile.mkdtemp()
        orig_dir = os.getcwd()
        try:
            _git_init(test_dir)
            os.chdir(test_dir)
            _git(test_dir, 'commit', '-q', '--allow-empty', '-m', 'base')
            base = _git(test_dir, 'rev-parse', 'HEAD')
            _git(test_dir, 'checkout', '-q', '--orphan', 'dts')
            _git(test_dir, 'commit', '-q', '--allow-empty', '-m', 'dts')
            _git(test_dir, 'checkout', '-q', 'master')
            for subject in ['serial: Fix it', 'ram: Fix it']:
                _git(test_dir, 'commit', '-q', '--allow-empty', '-m',
                     subject)
            last = _git(test_dir, 'rev-parse', 'HEAD')
            _git(test_dir, 'merge', '-q', '--allow-unrelated-histories',
                 '-m', "Subtree merge tag 'v7.1-dts' of dts repo [1] "
                 'into dts/upstream', 'dts')
            merge = _git(test_dir, 'rev-parse', 'HEAD')

            dbs = database.Database(self.db_path)
            dbs.start()
            dbs.source_set('master', base)
            dbs.commit()
            with terminal.capture():
                info, _ = control.get_next_commits(dbs, 'master')
            self.assertEqual(['serial: Fix it', 'ram: Fix it'],
                             [c.subject for c in info.commits])
            self.assertTrue(info.merge_found)
            self.assertEqual(last, info.advance_to)
            self.assertIsNone(info.subtree_update)

            # Once those are done, the subtree merge comes next
            dbs.source_set('master', last)
            with terminal.capture():
                info, _ = control.get_next_commits(dbs, 'master')
            self.assertEqual([], info.commits)
            self.assertEqual(merge, info.advance_to)
            self.assertEqual(('dts', 'v7.1-dts'), info.subtree_update)
            dbs.close()
        finally:
            os.chdir(orig_dir)
            shutil.rmtree(test_dir)

    def test_non_subtree_merge_has_no_subtree_update(self):
        """Test normal merges have subtree_update=None."""
        with terminal.capture():
            dbs = database.Database(self.db_path)
            dbs.start()
            dbs.source_set('us/next', 'base')
            dbs.commit()

            call_count = [0]

            def mock_git(pipe_list):  # pylint: disable=unused-argument
                call_count[0] += 1
                if call_count[0] == 1:
                    # Subject: not a subtree merge
                    return command.CommandResult(
                        stdout='Merge branch some-feature')
                if call_count[0] == 2:
                    # detect_sub_merges: rev-parse ^@
                    return command.CommandResult(
                        stdout='base\nside1\n')
                if call_count[0] == 3:
                    # detect_sub_merges: log --merges (no sub-merges)
                    return command.CommandResult(stdout='')
                if call_count[0] == 4:
                    # Commits in merge
                    return command.CommandResult(
                        stdout='aaa|aaa1|A|Commit 1|base\n')
                return command.CommandResult(stdout='')

            command.TEST_RESULT = mock_git

            info = control.find_unprocessed_commits(
                dbs, 'base', 'us/next', ['merge1'])

            self.assertIsNone(info.subtree_update)
            self.assertTrue(info.merge_found)
            self.assertEqual(len(info.commits), 1)
            dbs.close()


class TestApplySubtreeUpdate(unittest.TestCase):
    """Tests for apply_subtree_update function."""

    def setUp(self):
        """Set up test fixtures."""
        fd, self.db_path = tempfile.mkstemp(suffix='.db')
        os.close(fd)
        os.unlink(self.db_path)
        database.Database.instances.clear()

    def tearDown(self):
        """Clean up test fixtures."""
        if os.path.exists(self.db_path):
            os.unlink(self.db_path)
        database.Database.instances.clear()
        command.TEST_RESULT = None

    def test_apply_success(self):
        """Test apply_subtree_update succeeds and updates database."""
        with terminal.capture():
            dbs = database.Database(self.db_path)
            dbs.start()
            dbs.source_set('us/next', 'base')
            dbs.commit()

            args = argparse.Namespace(push=False, remote='ci',
                                      target='master')

            def run_git_handler(git_args):
                if 'rev-parse' in git_args:
                    # Parents of merge: first_parent squash_hash
                    return 'first_parent\nsquash_hash'
                if 'branch' in git_args and '--list' in git_args:
                    return ''
                if 'checkout' in git_args:
                    return ''
                if '--format=%s|%an' in git_args:
                    if 'squash_hash' in git_args:
                        return "Squashed 'dts/upstream/' changes|Author"
                    return "Subtree merge tag 'v6.15-dts'|Author"
                return ''

            mock_result = command.CommandResult(
                'Subtree updated', '', '', 0)
            with mock.patch.object(control, 'run_git',
                                   side_effect=run_git_handler):
                with mock.patch.object(
                        control.command, 'run_one',
                        return_value=mock_result):
                    ret = control.apply_subtree_update(
                        dbs, 'us/next', 'dts', 'v6.15-dts',
                        'merge_hash', 'ci', 'master',
                        push=args.push)

            self.assertEqual(ret, 0)

            # Source should be advanced past the merge
            self.assertEqual(dbs.source_get('us/next'), 'merge_hash')

            # Both commits should be in the database
            squash = dbs.commit_get('squash_hash')
            self.assertIsNotNone(squash)
            merge = dbs.commit_get('merge_hash')
            self.assertIsNotNone(merge)
            dbs.close()

    def test_apply_with_push(self):
        """Test apply_subtree_update creates MR when push is True."""
        with terminal.capture():
            dbs = database.Database(self.db_path)
            dbs.start()
            dbs.source_set('us/next', 'base')
            dbs.commit()

            args = argparse.Namespace(push=True, remote='ci',
                                      target='master')

            subject = ("Subtree merge tag 'v6.15-dts' of dts repo [1] into "
                       'dts/upstream')

            def run_git_handler(git_args):
                if 'rev-parse' in git_args:
                    return 'first_parent\nsquash_hash'
                if 'branch' in git_args and '--list' in git_args:
                    return ''
                if 'checkout' in git_args:
                    return ''
                if '--format=%s|%an' in git_args:
                    return 'Commit subject|Author'
                if '--format=%s' in git_args:
                    return subject
                return ''

            mr_info = {}

            def mock_push_mr(remote, branch, target, title, desc=''):
                mr_info['remote'] = remote
                mr_info['branch'] = branch
                mr_info['target'] = target
                mr_info['title'] = title
                return 'https://example.com/mr/1'

            mock_result = command.CommandResult('ok', '', '', 0)
            with mock.patch.object(control, 'run_git',
                                   side_effect=run_git_handler):
                with mock.patch.object(
                        control.command, 'run_one',
                        return_value=mock_result):
                    with mock.patch.object(
                            control.gitlab_api, 'push_and_create_mr',
                            side_effect=mock_push_mr):
                        ret = control.apply_subtree_update(
                            dbs, 'us/next', 'dts', 'v6.15-dts',
                            'merge_hash', 'ci', 'master',
                            push=args.push)

            self.assertEqual(ret, 0)
            self.assertEqual(mr_info['remote'], 'ci')
            self.assertEqual(mr_info['branch'], 'cherry-merge_hash')
            self.assertEqual(mr_info['target'], 'master')
            self.assertEqual(mr_info['title'], f'[pickman] {subject}')

            # get_pickman_mrs() must take the MR as one of pickman's, and
            # mr_subtree() must see what it updates
            self.assertIn('[pickman]', mr_info['title'])
            self.assertEqual(('dts', 'v6.15-dts'), control.mr_subtree(
                gitlab.PickmanMr(iid=1, title=mr_info['title'], web_url='',
                                 source_branch=mr_info['branch'],
                                 description='')))
            dbs.close()

    def test_apply_links_mr(self):
        """Test apply_subtree_update links the commits to the MR"""
        with terminal.capture():
            dbs = database.Database(self.db_path)
            dbs.start()
            dbs.source_set('us/next', 'base')
            dbs.commit()

            def run_git_handler(git_args):
                if 'rev-parse' in git_args:
                    return 'first_parent\nsquash_hash'
                if '--format=%s|%an' in git_args:
                    return 'Commit subject|Author'
                return ''

            with mock.patch.object(control, 'run_git',
                                   side_effect=run_git_handler), \
                 mock.patch.object(control, '_subtree_run_update',
                                   return_value=control.SUBTREE_OK), \
                 mock.patch.object(control.gitlab_api, 'push_and_create_mr',
                                   return_value=MR_URL):
                ret = control.apply_subtree_update(
                    dbs, 'us/next', 'dts', 'v6.15-dts', 'merge_hash', 'ci',
                    'master')

            self.assertEqual(ret, 0)
            rec = dbs.mergereq_get(5)
            self.assertEqual(('cherry-merge_hash', 'open', MR_URL),
                             (rec[2], rec[4], rec[5]))
            for chash in ['squash_hash', 'merge_hash']:
                commit = dbs.commit_get(chash)
                self.assertEqual((rec[0], 'applied'), (commit[3], commit[6]))
            dbs.close()

    def test_apply_push_defaults_to_true(self):
        """Test apply_subtree_update creates MR when push not specified."""
        with terminal.capture():
            dbs = database.Database(self.db_path)
            dbs.start()
            dbs.source_set('us/next', 'base')
            dbs.commit()

            def run_git_handler(git_args):
                if 'rev-parse' in git_args:
                    return 'first_parent\nsquash_hash'
                if 'branch' in git_args and '--list' in git_args:
                    return ''
                if 'checkout' in git_args:
                    return ''
                if '--format=%s|%an' in git_args:
                    return 'Commit subject|Author'
                return ''

            mr_created = [False]

            def mock_push_mr(remote, branch, target, title, desc=''):
                mr_created[0] = True
                return 'https://example.com/mr/1'

            mock_result = command.CommandResult('ok', '', '', 0)
            with mock.patch.object(control, 'run_git',
                                   side_effect=run_git_handler):
                with mock.patch.object(
                        control.command, 'run_one',
                        return_value=mock_result):
                    with mock.patch.object(
                            control.gitlab_api, 'push_and_create_mr',
                            side_effect=mock_push_mr):
                        ret = control.apply_subtree_update(
                            dbs, 'us/next', 'dts', 'v6.15-dts',
                            'merge_hash', 'ci', 'master')

            self.assertEqual(ret, 0)
            self.assertTrue(mr_created[0])
            dbs.close()

    def test_apply_checkout_failure(self):
        """Test apply_subtree_update returns 1 on checkout failure."""
        with terminal.capture():
            dbs = database.Database(self.db_path)
            dbs.start()
            dbs.source_set('us/next', 'base')
            dbs.commit()

            args = argparse.Namespace(push=False, remote='ci',
                                      target='master')

            def run_git_handler(git_args):
                if 'rev-parse' in git_args:
                    return 'first_parent\nsquash_hash'
                if 'checkout' in git_args:
                    raise command.CommandExc('checkout failed', None)
                if 'branch' in git_args and '--list' in git_args:
                    return ''
                return ''

            with mock.patch.object(control, 'run_git',
                                   side_effect=run_git_handler):
                ret = control.apply_subtree_update(
                    dbs, 'us/next', 'dts', 'v6.15-dts',
                    'merge_hash', 'ci', 'master',
                    push=args.push)

            self.assertEqual(ret, 1)
            # Source should not be advanced
            self.assertEqual(dbs.source_get('us/next'), 'base')
            dbs.close()

    def test_apply_from_remote(self):
        """Test apply_subtree_update starts from the fetched remote target

        The local target branch may be months old, so it must not be used
        """
        with terminal.capture():
            dbs = database.Database(self.db_path)
            dbs.start()
            dbs.source_set('us/next', 'base')
            dbs.commit()

            calls = []

            def run_git_handler(git_args):
                if 'rev-parse' in git_args:
                    return 'first_parent\nsquash_hash'
                if git_args[0] in ('fetch', 'checkout'):
                    calls.append(list(git_args))
                if 'log' in git_args:
                    return 'subject|author'
                return ''

            with mock.patch.object(control, 'run_git',
                                   side_effect=run_git_handler):
                with mock.patch.object(control, '_subtree_run_update',
                                       return_value=0):
                    ret = control.apply_subtree_update(
                        dbs, 'us/next', 'dts', 'v6.15-dts',
                        'merge_hash', 'ci', 'master', push=False)

            self.assertEqual(ret, 0)
            self.assertEqual(
                [['fetch', 'ci'],
                 ['checkout', '-B', 'cherry-merge_hash', 'ci/master']],
                calls)
            dbs.close()

    def test_apply_no_second_parent(self):
        """Test apply_subtree_update returns 1 when merge has no 2nd parent."""
        with terminal.capture():
            dbs = database.Database(self.db_path)
            dbs.start()
            dbs.source_set('us/next', 'base')
            dbs.commit()

            args = argparse.Namespace(push=False, remote='ci',
                                      target='master')

            # Only one parent
            with mock.patch.object(control, 'run_git',
                                   return_value='single_parent'):
                ret = control.apply_subtree_update(
                    dbs, 'us/next', 'dts', 'v6.15-dts',
                    'merge_hash', 'ci', 'master',
                    push=args.push)

            self.assertEqual(ret, 1)
            dbs.close()

    def test_apply_script_exception(self):
        """Test apply_subtree_update returns 1 on script exception."""
        with terminal.capture():
            dbs = database.Database(self.db_path)
            dbs.start()
            dbs.source_set('us/next', 'base')
            dbs.commit()

            args = argparse.Namespace(push=False, remote='ci',
                                      target='master')

            def run_git_handler(git_args):
                if 'rev-parse' in git_args:
                    return 'first_parent\nsquash_hash'
                if 'branch' in git_args and '--list' in git_args:
                    return ''
                if 'checkout' in git_args:
                    return ''
                return ''

            with mock.patch.object(control, 'run_git',
                                   side_effect=run_git_handler):
                with mock.patch.object(
                        control.command, 'run_one',
                        side_effect=Exception('script failed')):
                    ret = control.apply_subtree_update(
                        dbs, 'us/next', 'dts', 'v6.15-dts',
                        'merge_hash', 'ci', 'master',
                        push=args.push)

            self.assertEqual(ret, 1)
            # Source should not be advanced
            self.assertEqual(dbs.source_get('us/next'), 'base')
            dbs.close()

    def test_apply_merge_conflict(self):
        """Test apply_subtree_update aborts merge on non-conflict failure."""
        with terminal.capture():
            dbs = database.Database(self.db_path)
            dbs.start()
            dbs.source_set('us/next', 'base')
            dbs.commit()

            args = argparse.Namespace(push=False, remote='ci',
                                      target='master')

            merge_aborted = [False]

            def run_git_handler(git_args):
                if 'rev-parse' in git_args:
                    if '--verify' in git_args:
                        raise Exception('no MERGE_HEAD')
                    return 'first_parent\nsquash_hash'
                if 'branch' in git_args and '--list' in git_args:
                    return ''
                if 'checkout' in git_args:
                    return ''
                if 'merge' in git_args and '--abort' in git_args:
                    merge_aborted[0] = True
                    return ''
                return ''

            mock_result = command.CommandResult(
                '', 'CONFLICT (content): Merge conflict', '', 1)
            with mock.patch.object(control, 'run_git',
                                   side_effect=run_git_handler):
                with mock.patch.object(
                        control.command, 'run_one',
                        return_value=mock_result):
                    ret = control.apply_subtree_update(
                        dbs, 'us/next', 'dts', 'v6.15-dts',
                        'merge_hash', 'ci', 'master',
                        push=args.push)

            self.assertEqual(ret, 1)
            self.assertTrue(merge_aborted[0])
            # Source should not be advanced
            self.assertEqual(dbs.source_get('us/next'), 'base')
            dbs.close()

    def test_apply_merge_conflict_agent_resolves(self):
        """Test apply_subtree_update invokes agent on conflict and succeeds."""
        with terminal.capture():
            dbs = database.Database(self.db_path)
            dbs.start()
            dbs.source_set('us/next', 'base')
            dbs.commit()

            args = argparse.Namespace(push=False, remote='ci',
                                      target='master')

            def run_git_handler(git_args):
                if 'rev-parse' in git_args:
                    if '--verify' in git_args:
                        return 'abc123'
                    return 'first_parent\nsquash_hash'
                if 'branch' in git_args and '--list' in git_args:
                    return ''
                if 'checkout' in git_args:
                    return ''
                if '--format=%s|%an' in git_args:
                    return 'subject|author'
                return ''

            mock_result = command.CommandResult(
                '', 'CONFLICT (content): Merge conflict', '', 1)
            with mock.patch.object(control, 'run_git',
                                   side_effect=run_git_handler):
                with mock.patch.object(
                        control.command, 'run_one',
                        return_value=mock_result):
                    with mock.patch.object(
                            agent, 'resolve_subtree_conflicts',
                            return_value=(True, 'resolved ok')):
                        ret = control.apply_subtree_update(
                            dbs, 'us/next', 'dts', 'v6.15-dts',
                            'merge_hash', 'ci', 'master',
                            push=args.push)

            self.assertEqual(ret, 0)
            # Source should be advanced
            self.assertEqual(dbs.source_get('us/next'), 'merge_hash')
            dbs.close()

    def test_apply_merge_conflict_agent_fails(self):
        """Test apply_subtree_update aborts when agent fails to resolve."""
        with terminal.capture():
            dbs = database.Database(self.db_path)
            dbs.start()
            dbs.source_set('us/next', 'base')
            dbs.commit()

            args = argparse.Namespace(push=False, remote='ci',
                                      target='master')

            merge_aborted = [False]

            def run_git_handler(git_args):
                if 'rev-parse' in git_args:
                    if '--verify' in git_args:
                        return 'abc123'
                    return 'first_parent\nsquash_hash'
                if 'branch' in git_args and '--list' in git_args:
                    return ''
                if 'checkout' in git_args:
                    return ''
                if 'merge' in git_args and '--abort' in git_args:
                    merge_aborted[0] = True
                    return ''
                return ''

            mock_result = command.CommandResult(
                '', 'CONFLICT (content): Merge conflict', '', 1)
            with mock.patch.object(control, 'run_git',
                                   side_effect=run_git_handler):
                with mock.patch.object(
                        control.command, 'run_one',
                        return_value=mock_result):
                    with mock.patch.object(
                            agent, 'resolve_subtree_conflicts',
                            return_value=(False, 'failed')):
                        ret = control.apply_subtree_update(
                            dbs, 'us/next', 'dts', 'v6.15-dts',
                            'merge_hash', 'ci', 'master',
                            push=args.push)

            self.assertEqual(ret, 1)
            self.assertTrue(merge_aborted[0])
            # Source should not be advanced
            self.assertEqual(dbs.source_get('us/next'), 'base')
            dbs.close()


class TestPrepareApplySubtreeUpdate(unittest.TestCase):
    """Tests for prepare_apply handling of subtree updates."""

    def setUp(self):
        """Set up test fixtures."""
        fd, self.db_path = tempfile.mkstemp(suffix='.db')
        os.close(fd)
        os.unlink(self.db_path)
        self.old_db_fname = control.DB_FNAME
        control.DB_FNAME = self.db_path
        database.Database.instances.clear()

    def tearDown(self):
        """Clean up test fixtures."""
        control.DB_FNAME = self.old_db_fname
        if os.path.exists(self.db_path):
            os.unlink(self.db_path)
        database.Database.instances.clear()
        command.TEST_RESULT = None

    def test_prepare_apply_calls_subtree_update(self):
        """Test prepare_apply applies subtree update and retries."""
        with terminal.capture():
            dbs = database.Database(self.db_path)
            dbs.start()
            dbs.source_set('us/next', 'base')
            dbs.commit()

            subtree_info = control.NextCommitsInfo(
                [], True, 'merge1', ('dts', 'v6.15-dts'))
            normal_info = control.NextCommitsInfo([], False, None)

            call_count = [0]

            def mock_get_next(dbs_arg, source, _tip):
                call_count[0] += 1
                if call_count[0] == 1:
                    return subtree_info, None
                return normal_info, None

            with mock.patch.object(control, 'get_next_commits',
                                   side_effect=mock_get_next):
                with mock.patch.object(
                        control, 'apply_subtree_update',
                        return_value=0) as mock_apply:
                    info, ret = control.prepare_apply(
                        dbs, 'us/next', None, 'ci', 'master')

            # Should have called apply_subtree_update
            mock_apply.assert_called_once_with(
                dbs, 'us/next', 'dts', 'v6.15-dts', 'merge1',
                'ci', 'master')
            # No commits after retry, so returns None/0
            self.assertIsNone(info)
            self.assertEqual(ret, 0)
            dbs.close()

    def test_prepare_apply_subtree_update_failure(self):
        """Test prepare_apply returns error when subtree update fails."""
        with terminal.capture():
            dbs = database.Database(self.db_path)
            dbs.start()
            dbs.source_set('us/next', 'base')
            dbs.commit()

            subtree_info = control.NextCommitsInfo(
                [], True, 'merge1', ('dts', 'v6.15-dts'))

            with mock.patch.object(control, 'get_next_commits',
                                   return_value=(subtree_info, None)):
                with mock.patch.object(
                        control, 'apply_subtree_update',
                        return_value=1):
                    info, ret = control.prepare_apply(
                        dbs, 'us/next', None, 'ci', 'master')

            self.assertIsNone(info)
            self.assertEqual(ret, 1)
            dbs.close()

    def test_prepare_apply_subtree_without_remote(self):
        """Test prepare_apply returns error when subtree needs remote=None."""
        with terminal.capture():
            dbs = database.Database(self.db_path)
            dbs.start()
            dbs.source_set('us/next', 'base')
            dbs.commit()

            subtree_info = control.NextCommitsInfo(
                [], True, 'merge1', ('dts', 'v6.15-dts'))

            with mock.patch.object(control, 'get_next_commits',
                                   return_value=(subtree_info, None)):
                info, ret = control.prepare_apply(
                    dbs, 'us/next', None)

            self.assertIsNone(info)
            self.assertEqual(ret, 1)
            dbs.close()


class TestNextCommitsInfoDefault(unittest.TestCase):
    """Tests for NextCommitsInfo subtree_update default value."""

    def test_default_subtree_update_is_none(self):
        """Test NextCommitsInfo defaults subtree_update to None."""
        info = control.NextCommitsInfo([], False, None)
        self.assertIsNone(info.subtree_update)

    def test_explicit_subtree_update(self):
        """Test NextCommitsInfo accepts explicit subtree_update."""
        info = control.NextCommitsInfo([], True, 'hash1',
                                       ('dts', 'v6.15-dts'))
        self.assertEqual(info.subtree_update, ('dts', 'v6.15-dts'))

    def test_explicit_none_subtree_update(self):
        """Test NextCommitsInfo accepts explicit None subtree_update."""
        info = control.NextCommitsInfo([], False, None, None)
        self.assertIsNone(info.subtree_update)


class TestSubtreeMergeRegex(unittest.TestCase):
    """Tests for RE_SUBTREE_MERGE regex pattern."""

    def test_matches_dts_merge(self):
        """Test regex matches dts subtree merge subject."""
        subject = ("Subtree merge tag 'v6.15-dts' of "
                   "https://git.kernel.org/pub/scm/linux/kernel/git/"
                   "devicetree/devicetree-rebasing.git into dts/upstream")
        match = control.RE_SUBTREE_MERGE.match(subject)
        self.assertIsNotNone(match)
        self.assertEqual(match.group(1), 'v6.15-dts')
        self.assertEqual(match.group(2), 'dts/upstream')

    def test_matches_mbedtls_merge(self):
        """Test regex matches mbedtls subtree merge subject."""
        subject = ("Subtree merge tag 'v3.6.2' of "
                   "https://github.com/Mbed-TLS/mbedtls.git into "
                   "lib/mbedtls/external/mbedtls")
        match = control.RE_SUBTREE_MERGE.match(subject)
        self.assertIsNotNone(match)
        self.assertEqual(match.group(1), 'v3.6.2')
        self.assertEqual(match.group(2), 'lib/mbedtls/external/mbedtls')

    def test_matches_lwip_merge(self):
        """Test regex matches lwip subtree merge subject."""
        subject = ("Subtree merge tag 'STABLE-2_2_0' of "
                   "https://git.savannah.gnu.org/git/lwip.git into "
                   "lib/lwip/lwip")
        match = control.RE_SUBTREE_MERGE.match(subject)
        self.assertIsNotNone(match)
        self.assertEqual(match.group(1), 'STABLE-2_2_0')
        self.assertEqual(match.group(2), 'lib/lwip/lwip')

    def test_no_match_normal_merge(self):
        """Test regex does not match normal merge subjects."""
        subject = "Merge branch 'feature-xyz' into main"
        match = control.RE_SUBTREE_MERGE.match(subject)
        self.assertIsNone(match)

    def test_no_match_squash_commit(self):
        """Test regex does not match subtree squash commits."""
        subject = ("Squashed 'dts/upstream/' changes from "
                   "v6.14-dts..v6.15-dts")
        match = control.RE_SUBTREE_MERGE.match(subject)
        self.assertIsNone(match)


class TestDoCommitSourceResolveError(unittest.TestCase):
    """Tests for do_commit_source error handling."""

    def setUp(self):
        """Set up test fixtures."""
        fd, self.db_path = tempfile.mkstemp(suffix='.db')
        os.close(fd)
        os.unlink(self.db_path)
        self.old_db_fname = control.DB_FNAME
        control.DB_FNAME = self.db_path
        database.Database.instances.clear()

    def tearDown(self):
        """Clean up test fixtures."""
        control.DB_FNAME = self.old_db_fname
        if os.path.exists(self.db_path):
            os.unlink(self.db_path)
        database.Database.instances.clear()
        command.TEST_RESULT = None

    def test_commit_source_resolve_error(self):
        """Test commit-source fails when commit can't be resolved."""
        with terminal.capture():
            dbs = database.Database(self.db_path)
            dbs.start()
            dbs.source_set('us/next', 'oldcommit12345')
            dbs.commit()

        database.Database.instances.clear()

        def mock_git_fail(**_kwargs):
            raise command.CommandExc('git error', command.CommandResult())

        command.TEST_RESULT = mock_git_fail

        args = argparse.Namespace(cmd='commit-source', source='us/next',
                                  commit='badcommit')
        with terminal.capture() as (_, stderr):
            ret = control.do_commit_source(args, None)
        self.assertEqual(ret, 1)
        self.assertIn('Could not resolve', stderr.getvalue())


def _make_switch_mock(seed_reachable=True, new_source_valid=True,
                      at_resolves_to=None):
    """Build a TEST_RESULT callable for switch-source tests.

    Args:
        seed_reachable (bool): Whether merge-base --is-ancestor returns 0
        new_source_valid (bool): Whether rev-parse --verify of the new source
            succeeds
        at_resolves_to (str or None): If set, what `git rev-parse <at>` returns
    """
    def handler(pipe_list=None, **_):
        cmd = list(pipe_list[0])
        if cmd[:3] == ['git', 'merge-base', '--is-ancestor']:
            return command.CommandResult(
                stdout='', return_code=0 if seed_reachable else 1)
        if cmd[:3] == ['git', 'rev-parse', '--verify']:
            if new_source_valid:
                return command.CommandResult(stdout='deadbeef\n',
                                             return_code=0)
            return command.CommandResult(stdout='', return_code=128)
        if (cmd[:4] == ['git', 'show', '-s', '--pretty=format:%H']
                and at_resolves_to is not None):
            return command.CommandResult(stdout=f'{at_resolves_to}\n',
                                         return_code=0)
        raise AssertionError(f'unexpected command: {cmd}')
    return handler


class TestSwitchSource(unittest.TestCase):
    """Tests for switch-source command."""

    def setUp(self):
        """Set up test fixtures."""
        fd, self.db_path = tempfile.mkstemp(suffix='.db')
        os.close(fd)
        os.unlink(self.db_path)
        self.old_db_fname = control.DB_FNAME
        control.DB_FNAME = self.db_path
        database.Database.instances.clear()
        command.TEST_RESULT = _make_switch_mock()

    def tearDown(self):
        """Clean up test fixtures."""
        control.DB_FNAME = self.old_db_fname
        if os.path.exists(self.db_path):
            os.unlink(self.db_path)
        database.Database.instances.clear()
        command.TEST_RESULT = None

    def _seed_source(self, name, commit):
        """Seed (or update) a tracked source entry in the DB."""
        with terminal.capture():
            dbs = database.Database(self.db_path)
            dbs.start()
            dbs.source_set(name, commit)
            dbs.commit()
            dbs.close()
        database.Database.instances.clear()

    def _get_source(self, name):
        """Read a tracked source's commit from the DB."""
        with terminal.capture():
            dbs = database.Database(self.db_path)
            dbs.start()
            commit = dbs.source_get(name)
            dbs.close()
        return commit

    def _run(self, **overrides):
        """Invoke do_pickman with default switch-source args.

        Args:
            **overrides: Namespace attributes to override (e.g. force=True)

        Returns:
            tuple: (ret, stdout, stderr) where stdout and stderr are strings
        """
        args = argparse.Namespace(
            cmd='switch-source', old_source='us/next',
            new_source='us/master', at=None, force=False)
        for key, val in overrides.items():
            setattr(args, key, val)
        with terminal.capture() as (stdout, stderr):
            ret = control.do_pickman(args)
        return ret, stdout.getvalue(), stderr.getvalue()

    def test_switch_source_success(self):
        """Switch copies the old source's last_commit to the new source."""
        self._seed_source('us/next', 'oldcommit12345')

        ret, stdout, _ = self._run()
        self.assertEqual(ret, 0)
        self.assertIn("'us/next' -> 'us/master'", stdout)

        self.assertEqual(self._get_source('us/master'), 'oldcommit12345')
        # Old entry preserved
        self.assertEqual(self._get_source('us/next'), 'oldcommit12345')

    def test_switch_source_old_not_found(self):
        """Switch fails when the old source isn't tracked."""
        ret, _, stderr = self._run()
        self.assertEqual(ret, 1)
        self.assertIn("Source 'us/next' not found", stderr)

    def test_switch_source_new_invalid(self):
        """Switch fails when the new source is not a valid git ref."""
        self._seed_source('us/next', 'oldcommit12345')
        command.TEST_RESULT = _make_switch_mock(new_source_valid=False)

        ret, _, stderr = self._run(new_source='nope')
        self.assertEqual(ret, 1)
        self.assertIn("not a valid git ref", stderr)

    def test_switch_source_seed_unreachable(self):
        """Switch fails when seed isn't an ancestor of the new source."""
        self._seed_source('us/next', 'oldcommit12345')
        command.TEST_RESULT = _make_switch_mock(seed_reachable=False)

        ret, _, stderr = self._run()
        self.assertEqual(ret, 1)
        self.assertIn("not reachable from 'us/master'", stderr)

    def test_switch_source_already_tracked_no_force(self):
        """Switch refuses to overwrite an existing new-source entry."""
        self._seed_source('us/next', 'oldcommit12345')
        self._seed_source('us/master', 'existing12345')

        ret, _, stderr = self._run()
        self.assertEqual(ret, 1)
        self.assertIn('already tracked', stderr)

    def test_switch_source_already_tracked_force(self):
        """--force overwrites an existing new-source entry."""
        self._seed_source('us/next', 'oldcommit12345')
        self._seed_source('us/master', 'existing12345')

        ret, stdout, _ = self._run(force=True)
        self.assertEqual(ret, 0)
        self.assertIn('overwritten', stdout)

        self.assertEqual(self._get_source('us/master'), 'oldcommit12345')

    def test_switch_source_at_override(self):
        """--at uses the specified commit instead of the inherited one."""
        self._seed_source('us/next', 'oldcommit12345')
        command.TEST_RESULT = _make_switch_mock(
            at_resolves_to='newcommit98765')

        ret, stdout, _ = self._run(at='HEAD')
        self.assertEqual(ret, 0)
        self.assertIn('newcommit987', stdout)

        self.assertEqual(self._get_source('us/master'), 'newcommit98765')


class TestRewind(unittest.TestCase):
    """Tests for rewind command."""

    def setUp(self):
        """Set up test fixtures."""
        fd, self.db_path = tempfile.mkstemp(suffix='.db')
        os.close(fd)
        os.unlink(self.db_path)
        self.old_db_fname = control.DB_FNAME
        control.DB_FNAME = self.db_path
        database.Database.instances.clear()

    def tearDown(self):
        """Clean up test fixtures."""
        control.DB_FNAME = self.old_db_fname
        if os.path.exists(self.db_path):
            os.unlink(self.db_path)
        database.Database.instances.clear()
        command.TEST_RESULT = None

    def test_rewind_source_not_found(self):
        """Test rewind with unknown source."""
        with terminal.capture():
            dbs = database.Database(self.db_path)
            dbs.start()
            dbs.close()

        database.Database.instances.clear()

        args = argparse.Namespace(cmd='rewind', source='unknown', count=1,
                                  force=True, remote='ci')
        with terminal.capture() as (_, stderr):
            ret = control.do_pickman(args)
        self.assertEqual(ret, 1)
        self.assertIn("Source 'unknown' not found", stderr.getvalue())

    def test_rewind_dry_run(self):
        """Test rewind dry run shows what would happen without executing."""
        with terminal.capture():
            dbs = database.Database(self.db_path)
            dbs.start()
            dbs.source_set('us/next', 'current_hash')
            source_id = dbs.source_get_id('us/next')
            dbs.commit_add('commit_a', source_id, 'Commit A', 'Author')
            dbs.commit_add('commit_b', source_id, 'Commit B', 'Author')
            dbs.commit()
            dbs.close()

        database.Database.instances.clear()

        def mock_git(pipe_list):
            cmd = pipe_list[0] if pipe_list else []
            if '--merges' in cmd:
                return command.CommandResult(
                    stdout='current_hash|current1|Current merge\n'
                           'prev_hash|prev1234|Previous merge\n')
            if 'rev-list' in cmd:
                return command.CommandResult(
                    stdout='commit_a\ncommit_b\n')
            if 'branch' in cmd and '--list' in cmd:
                return command.CommandResult(stdout='')
            return command.CommandResult(stdout='')

        command.TEST_RESULT = mock_git

        args = argparse.Namespace(cmd='rewind', source='us/next', count=1,
                                  force=False, remote='ci')
        with terminal.capture() as (stdout, _):
            ret = control.do_pickman(args)
        self.assertEqual(ret, 0)
        output = stdout.getvalue()
        self.assertIn('dry run', output)
        self.assertIn('prev1234', output)
        self.assertIn('2', output)  # 2 commits to delete
        self.assertIn('--force', output)

        # Verify database was NOT modified
        database.Database.instances.clear()
        with terminal.capture():
            dbs = database.Database(self.db_path)
            dbs.start()
            self.assertEqual(dbs.source_get('us/next'), 'current_hash')
            self.assertIsNotNone(dbs.commit_get('commit_a'))
            self.assertIsNotNone(dbs.commit_get('commit_b'))
            dbs.close()

    def test_rewind_one_merge(self):
        """Test rewinding by one merge with --force."""
        with terminal.capture():
            dbs = database.Database(self.db_path)
            dbs.start()
            dbs.source_set('us/next', 'current_hash')
            source_id = dbs.source_get_id('us/next')
            # Add some commits that should be deleted
            dbs.commit_add('commit_a', source_id, 'Commit A', 'Author')
            dbs.commit_add('commit_b', source_id, 'Commit B', 'Author')
            dbs.commit()
            dbs.close()

        database.Database.instances.clear()

        def mock_git(pipe_list):
            cmd = pipe_list[0] if pipe_list else []
            if '--merges' in cmd:
                return command.CommandResult(
                    stdout='current_hash|current1|Current merge\n'
                           'prev_hash|prev1234|Previous merge\n')
            if 'rev-list' in cmd:
                return command.CommandResult(
                    stdout='commit_a\ncommit_b\n')
            if 'branch' in cmd and '--list' in cmd:
                return command.CommandResult(stdout='')
            return command.CommandResult(stdout='')

        command.TEST_RESULT = mock_git

        args = argparse.Namespace(cmd='rewind', source='us/next', count=1,
                                  force=True, remote='ci')
        with terminal.capture() as (stdout, _):
            ret = control.do_pickman(args)
        self.assertEqual(ret, 0)
        output = stdout.getvalue()
        self.assertIn('prev1234', output)
        self.assertIn('Deleted 2 commit(s)', output)

        # Verify source was updated
        database.Database.instances.clear()
        with terminal.capture():
            dbs = database.Database(self.db_path)
            dbs.start()
            self.assertEqual(dbs.source_get('us/next'), 'prev_hash')
            # Commits should be deleted
            self.assertIsNone(dbs.commit_get('commit_a'))
            self.assertIsNone(dbs.commit_get('commit_b'))
            dbs.close()

    def test_rewind_shows_mr_details(self):
        """Test rewind shows MR numbers, titles and URLs."""
        with terminal.capture():
            dbs = database.Database(self.db_path)
            dbs.start()
            dbs.source_set('us/next', 'current_hash')
            dbs.commit()
            dbs.close()

        database.Database.instances.clear()

        def mock_git(pipe_list):
            cmd = pipe_list[0] if pipe_list else []
            if '--merges' in cmd:
                return command.CommandResult(
                    stdout='current_hash|current1|Current merge\n'
                           'prev_hash|prev1234|Previous merge\n')
            if 'rev-list' in cmd:
                return command.CommandResult(
                    stdout='abc1234ffffff\ndef5678aaaaaa\n')
            if 'branch' in cmd and '--list' in cmd:
                return command.CommandResult(
                    stdout='  ci/cherry-abc1234f\n'
                           '  ci/cherry-other99\n')
            return command.CommandResult(stdout='')

        command.TEST_RESULT = mock_git

        mock_mrs = [
            gitlab.PickmanMr(
                iid=541, title='[pickman] Some cherry-pick',
                web_url='https://gitlab.com/proj/-/merge_requests/541',
                source_branch='cherry-abc1234f',
                description='desc'),
            gitlab.PickmanMr(
                iid=540, title='[pickman] Unrelated MR',
                web_url='https://gitlab.com/proj/-/merge_requests/540',
                source_branch='cherry-zzz9999',
                description='desc'),
        ]

        args = argparse.Namespace(cmd='rewind', source='us/next', count=1,
                                  force=False, remote='ci')
        with mock.patch.object(gitlab, 'get_open_pickman_mrs',
                               return_value=mock_mrs):
            with terminal.capture() as (stdout, _):
                ret = control.do_pickman(args)
        self.assertEqual(ret, 0)
        output = stdout.getvalue()
        self.assertIn('!541', output)
        self.assertIn('[pickman] Some cherry-pick', output)
        self.assertIn('merge_requests/541', output)
        # Unrelated MR should not appear
        self.assertNotIn('!540', output)
        self.assertIn('MRs to delete', output)

    def test_rewind_shows_branches_when_api_unavailable(self):
        """Test rewind falls back to branch names when GitLab unavailable."""
        with terminal.capture():
            dbs = database.Database(self.db_path)
            dbs.start()
            dbs.source_set('us/next', 'current_hash')
            dbs.commit()
            dbs.close()

        database.Database.instances.clear()

        def mock_git(pipe_list):
            cmd = pipe_list[0] if pipe_list else []
            if '--merges' in cmd:
                return command.CommandResult(
                    stdout='current_hash|current1|Current merge\n'
                           'prev_hash|prev1234|Previous merge\n')
            if 'rev-list' in cmd:
                return command.CommandResult(
                    stdout='abc1234ffffff\n')
            if 'branch' in cmd and '--list' in cmd:
                return command.CommandResult(
                    stdout='  ci/cherry-abc1234f\n')
            return command.CommandResult(stdout='')

        command.TEST_RESULT = mock_git

        args = argparse.Namespace(cmd='rewind', source='us/next', count=1,
                                  force=False, remote='ci')
        # GitLab API returns None (unavailable)
        with mock.patch.object(gitlab, 'get_open_pickman_mrs',
                               return_value=None):
            with terminal.capture() as (stdout, _):
                ret = control.do_pickman(args)
        self.assertEqual(ret, 0)
        output = stdout.getvalue()
        self.assertIn('cherry-abc1234f', output)
        self.assertIn('Branches to check', output)

    def test_rewind_two_merges(self):
        """Test rewinding by two merges with --force."""
        with terminal.capture():
            dbs = database.Database(self.db_path)
            dbs.start()
            dbs.source_set('us/next', 'current_hash')
            dbs.commit()
            dbs.close()

        database.Database.instances.clear()

        def mock_git(pipe_list):
            cmd = pipe_list[0] if pipe_list else []
            if '--merges' in cmd:
                return command.CommandResult(
                    stdout='current_hash|current1|Current merge\n'
                           'mid_hash|mid12345|Middle merge\n'
                           'old_hash|old12345|Old merge\n')
            if 'rev-list' in cmd:
                return command.CommandResult(stdout='')
            if 'branch' in cmd and '--list' in cmd:
                return command.CommandResult(stdout='')
            return command.CommandResult(stdout='')

        command.TEST_RESULT = mock_git

        args = argparse.Namespace(cmd='rewind', source='us/next', count=2,
                                  force=True, remote='ci')
        with terminal.capture() as (stdout, _):
            ret = control.do_pickman(args)
        self.assertEqual(ret, 0)
        self.assertIn('old12345', stdout.getvalue())

        # Verify source was updated to old_hash
        database.Database.instances.clear()
        with terminal.capture():
            dbs = database.Database(self.db_path)
            dbs.start()
            self.assertEqual(dbs.source_get('us/next'), 'old_hash')
            dbs.close()

    def test_rewind_not_enough_merges(self):
        """Test rewind fails when not enough merges in history."""
        with terminal.capture():
            dbs = database.Database(self.db_path)
            dbs.start()
            dbs.source_set('us/next', 'current_hash')
            dbs.commit()
            dbs.close()

        database.Database.instances.clear()

        def mock_git(pipe_list):
            cmd = pipe_list[0] if pipe_list else []
            if '--merges' in cmd:
                # Only one merge (the current position)
                return command.CommandResult(
                    stdout='current_hash|current1|Current merge\n')
            return command.CommandResult(stdout='')

        command.TEST_RESULT = mock_git

        args = argparse.Namespace(cmd='rewind', source='us/next', count=1,
                                  force=True, remote='ci')
        with terminal.capture() as (_, stderr):
            ret = control.do_pickman(args)
        self.assertEqual(ret, 1)
        self.assertIn('Not enough merges', stderr.getvalue())

    def test_parse_rewind(self):
        """Test parsing rewind command."""
        args = pickman.parse_args(['rewind', 'us/next'])
        self.assertEqual(args.cmd, 'rewind')
        self.assertEqual(args.source, 'us/next')
        self.assertEqual(args.count, 1)
        self.assertFalse(args.force)
        self.assertEqual(args.remote, 'ci')

    def test_parse_rewind_with_count(self):
        """Test parsing rewind command with count."""
        args = pickman.parse_args(['rewind', 'us/next', '-c', '3'])
        self.assertEqual(args.cmd, 'rewind')
        self.assertEqual(args.source, 'us/next')
        self.assertEqual(args.count, 3)

    def test_parse_rewind_with_force(self):
        """Test parsing rewind command with --force."""
        args = pickman.parse_args(['rewind', 'us/next', '-c', '2', '-f'])
        self.assertEqual(args.cmd, 'rewind')
        self.assertEqual(args.count, 2)
        self.assertTrue(args.force)


class TestDoPushBranch(unittest.TestCase):
    """Tests for do_push_branch command."""

    def test_push_branch_success(self):
        """Test successful push."""
        tout.init(tout.INFO)
        args = argparse.Namespace(cmd='push-branch', branch='test-branch',
                                  remote='ci', force=False, run_ci=False)
        with mock.patch.object(gitlab, 'push_branch',
                               return_value=True) as mock_push:
            with terminal.capture():
                ret = control.do_push_branch(args, None)
        self.assertEqual(ret, 0)
        mock_push.assert_called_once_with('ci', 'test-branch', False,
                                          skip_ci=True)

    def test_push_branch_force(self):
        """Test force push."""
        tout.init(tout.INFO)
        args = argparse.Namespace(cmd='push-branch', branch='test-branch',
                                  remote='origin', force=True, run_ci=False)
        with mock.patch.object(gitlab, 'push_branch',
                               return_value=True) as mock_push:
            with terminal.capture():
                ret = control.do_push_branch(args, None)
        self.assertEqual(ret, 0)
        mock_push.assert_called_once_with('origin', 'test-branch', True,
                                          skip_ci=True)

    def test_push_branch_failure(self):
        """Test push failure."""
        tout.init(tout.INFO)
        args = argparse.Namespace(cmd='push-branch', branch='test-branch',
                                  remote='ci', force=False, run_ci=False)
        with mock.patch.object(
                gitlab, 'push_branch',
                side_effect=command.CommandExc(
                    'push failed', command.CommandResult())):
            with terminal.capture():
                ret = control.do_push_branch(args, None)
        self.assertEqual(ret, 1)


class TestDoPickmanUnknownCommand(unittest.TestCase):
    """Tests for do_pickman with unknown command."""

    def setUp(self):
        """Set up test fixtures."""
        fd, self.db_path = tempfile.mkstemp(suffix='.db')
        os.close(fd)
        os.unlink(self.db_path)
        self.old_db_fname = control.DB_FNAME
        control.DB_FNAME = self.db_path
        database.Database.instances.clear()

    def tearDown(self):
        """Clean up test fixtures."""
        control.DB_FNAME = self.old_db_fname
        if os.path.exists(self.db_path):
            os.unlink(self.db_path)
        database.Database.instances.clear()

    def test_unknown_command(self):
        """Test do_pickman returns 1 for unknown command."""
        args = argparse.Namespace(cmd='unknown-command')
        with terminal.capture():
            ret = control.do_pickman(args)
        self.assertEqual(ret, 1)

    def test_no_db(self):
        """Test that a command which does not use the database skips it"""
        handler = mock.Mock(return_value=0)
        with mock.patch.dict(control.COMMANDS, {'check-external': handler}):
            ret = control.do_pickman(argparse.Namespace(cmd='check-external'))
        self.assertEqual(0, ret)
        self.assertIsNone(handler.call_args[0][1])
        self.assertFalse(os.path.exists(self.db_path))

    def test_no_db_commands(self):
        """Test that the commands which skip the database never use it"""
        for cmd in sorted(control.NO_DB_COMMANDS):
            tree = ast.parse(inspect.getsource(control.COMMANDS[cmd]))
            names = {node.id for node in ast.walk(tree)
                     if isinstance(node, ast.Name)}
            self.assertNotIn('dbs', names, cmd)


class TestDoReviewWithMrs(unittest.TestCase):
    """Tests for do_review with open MRs."""

    def test_review_with_mrs_no_comments(self):
        """Test review with open MRs but no comments."""
        tout.init(tout.INFO)

        mock_mr = gitlab.PickmanMr(
            iid=123,
            title='[pickman] Test MR',
            web_url='https://gitlab.com/mr/123',
            source_branch='cherry-test',
            description='Test',
        )
        with mock.patch.object(control, 'run_git'):
            with mock.patch.object(gitlab, 'get_open_pickman_mrs',
                                   return_value=[mock_mr]):
                with mock.patch.object(gitlab, 'get_mr_comments',
                                       return_value=[]):
                    args = argparse.Namespace(cmd='review', remote='ci',
                                              target='master')
                    with terminal.capture() as (stdout, _):
                        ret = control.do_review(args, None)

        self.assertEqual(ret, 0)
        self.assertIn('Found 1 open pickman MR', stdout.getvalue())


class TestProcessMergedMrs(unittest.TestCase):
    """Tests for process_merged_mrs function."""

    def setUp(self):
        """Set up test fixtures."""
        fd, self.db_path = tempfile.mkstemp(suffix='.db')
        os.close(fd)
        os.unlink(self.db_path)
        database.Database.instances.clear()

    def tearDown(self):
        """Clean up test fixtures."""
        if os.path.exists(self.db_path):
            os.unlink(self.db_path)
        database.Database.instances.clear()
        command.TEST_RESULT = None

    def test_process_merged_mrs_updates_newer(self):
        """Test that newer commits update the database."""
        with terminal.capture():
            dbs = database.Database(self.db_path)
            dbs.start()
            dbs.source_set('us/next', 'aaa111aaa111aaa111aaa111aaa111aaa111aaa')
            dbs.commit()

            merged_mrs = [gitlab.PickmanMr(
                iid=100,
                title='[pickman] Test MR',
                description='## 2025-01-01: us/next\n\n- bbb222b Subject',
                source_branch='cherry-test',
                web_url='https://gitlab.com/mr/100',
            )]

            def mock_git(args):
                if args[0] == 'rev-parse':
                    return 'bbb222bbb222bbb222bbb222bbb222bbb222bbb2'
                if args[0] == 'merge-base':
                    # current is ancestor of last_hash (newer)
                    return ''
                return ''

            with mock.patch.object(gitlab, 'get_merged_pickman_mrs',
                                   return_value=merged_mrs):
                with mock.patch.object(control, 'run_git', mock_git):
                    processed = control.process_merged_mrs('ci', 'us/next', dbs)

            self.assertEqual(processed, 1)
            new_commit = dbs.source_get('us/next')
            self.assertEqual(new_commit,
                             'bbb222bbb222bbb222bbb222bbb222bbb222bbb2')

            dbs.close()

    def test_process_merged_mrs_skips_older(self):
        """Test that older commits don't update the database."""
        with terminal.capture():
            dbs = database.Database(self.db_path)
            dbs.start()
            dbs.source_set('us/next',
                              'bbb222bbb222bbb222bbb222bbb222bbb222bbb2')
            dbs.commit()

            merged_mrs = [gitlab.PickmanMr(
                iid=100,
                title='[pickman] Test MR',
                description='## 2025-01-01: us/next\n\n- aaa111a Subject',
                source_branch='cherry-test',
                web_url='https://gitlab.com/mr/100',
            )]

            def mock_git(args):
                if args[0] == 'rev-parse':
                    return 'aaa111aaa111aaa111aaa111aaa111aaa111aaa1'
                if args[0] == 'merge-base':
                    # current is NOT ancestor of last_hash (older)
                    raise RuntimeError('Not an ancestor')
                return ''

            with mock.patch.object(gitlab, 'get_merged_pickman_mrs',
                                   return_value=merged_mrs):
                with mock.patch.object(control, 'run_git', mock_git):
                    processed = control.process_merged_mrs('ci', 'us/next', dbs)

            self.assertEqual(processed, 0)
            # Should remain unchanged
            current = dbs.source_get('us/next')
            self.assertEqual(current,
                             'bbb222bbb222bbb222bbb222bbb222bbb222bbb2')

            dbs.close()

    @staticmethod
    def _process(merged_mrs, dbs):
        """Process some merged MRs for us/next

        Returns:
            tuple: Number of MRs processed, output
        """
        tout.init(tout.INFO)
        try:
            with mock.patch.object(gitlab, 'get_merged_pickman_mrs',
                                   return_value=merged_mrs), \
                    terminal.capture() as (stdout, _):
                processed = control.process_merged_mrs('ci', 'us/next', dbs)
        finally:
            tout.init(tout.WARNING)
        return processed, stdout.getvalue()

    def test_process_merged_mrs_marks_merged(self):
        """Test that each merged MR with a record is marked as merged"""
        dbs = database.Database(self.db_path)
        dbs.start()
        self.addCleanup(dbs.close)
        dbs.source_set('us/next', 'a' * 40)
        sid = dbs.source_get_id('us/next')
        for iid in (100, 101, 102):
            dbs.mergereq_add(sid, f'cherry-{iid}', iid, 'open',
                             f'https://gitlab.com/mr/{iid}', '2026-11-21')
        dbs.mergereq_set_status(102, 'merged')
        dbs.commit()

        # An MR from another source, and one with no record, are fine too
        merged_mrs = [gitlab.PickmanMr(
            iid=iid, title='[pickman] Test MR',
            description='## 2025-01-01: us/main\n\n- bbb222b Subject',
            source_branch=f'cherry-{iid}',
            web_url=f'https://gitlab.com/mr/{iid}') for iid in (100, 102, 103)]
        processed, out = self._process(merged_mrs, dbs)
        self.assertEqual(0, processed)
        self.assertEqual('Marked 1 merge request(s) as merged\n', out)
        self.assertEqual('merged', dbs.mergereq_get(100)[4])
        self.assertEqual('open', dbs.mergereq_get(101)[4])
        self.assertEqual('merged', dbs.mergereq_get(102)[4])

        # The change is committed, so another connection sees it
        conn = sqlite3.connect(self.db_path)
        self.addCleanup(conn.close)
        self.assertEqual([('merged',)], conn.execute(
            'SELECT status FROM mergereq WHERE mr_id = 100').fetchall())

        # Nothing more to mark, so nothing is said
        self.assertEqual((0, ''), self._process(merged_mrs, dbs))


class TestCheck(unittest.TestCase):
    """Tests for check command."""

    def setUp(self):
        """Set up test fixtures."""
        self.old_branch = 'old-branch'

    def test_parse_git_stat_output(self):
        """Test parsing git show --stat output."""
        stat_output = """commit abc123def456
Author: Test Author <test@example.com>
Date:   Mon Jan 15 10:30:00 2024 -0600

    Test commit message

 file1.c | 15 +++++++++++++++
 file2.h |  3 +--
 2 files changed, 16 insertions(+), 2 deletions(-)"""

        result = control.parse_git_stat_output(stat_output)
        files, insertions, deletions, file_set = result
        self.assertEqual(files, 2)
        self.assertEqual(insertions, 16)
        self.assertEqual(deletions, 2)
        self.assertEqual(file_set, {'file1.c', 'file2.h'})

    def test_parse_git_stat_output_empty(self):
        """Test parsing empty git show --stat output."""
        stat_output = """commit abc123def456
Author: Test Author <test@example.com>
Date:   Mon Jan 15 10:30:00 2024 -0600

    Empty commit message

 0 files changed"""

        result = control.parse_git_stat_output(stat_output)
        files, insertions, deletions, file_set = result
        self.assertEqual(files, 0)
        self.assertEqual(insertions, 0)
        self.assertEqual(deletions, 0)
        self.assertEqual(file_set, set())

    def test_calc_ratio_identical(self):
        """Test delta ratio calculation for identical commits."""
        orig_stats = control.GitStat(2, 15, 3, {'file1.c', 'file2.h'})
        cherry_stats = control.GitStat(2, 15, 3, {'file1.c', 'file2.h'})

        ratio = control.calc_ratio(orig_stats, cherry_stats)
        self.assertEqual(ratio, 0.0)

    def test_calc_ratio_different_files(self):
        """Test delta ratio calculation for different files."""
        orig_stats = control.GitStat(2, 15, 3, {'file1.c', 'file2.h'})
        cherry_stats = control.GitStat(
            3, 15, 3, {'file1.c', 'file2.h', 'file3.c'})

        ratio = control.calc_ratio(orig_stats, cherry_stats)
        self.assertGreater(ratio, 0.0)
        self.assertLessEqual(ratio, 1.0)

    def test_calc_ratio_different_lines(self):
        """Test delta ratio calculation for different line counts."""
        orig_stats = control.GitStat(2, 15, 3, {'file1.c', 'file2.h'})
        cherry_stats = control.GitStat(2, 30, 6, {'file1.c', 'file2.h'})

        ratio = control.calc_ratio(orig_stats, cherry_stats)
        self.assertGreater(ratio, 0.0)
        self.assertLessEqual(ratio, 1.0)

    def test_get_orig_commit(self):
        """Test finding original commit from cherry-pick message."""
        with mock.patch('pickman.control.run_git') as mock_run_git:
            commit_msg = """Test commit subject

This is the commit body.

(cherry picked from commit abc123def456789)
"""
            mock_run_git.return_value = commit_msg

            orig = control.get_orig_commit('def456abc123')
            self.assertEqual(orig, 'abc123def456789')

    def test_get_orig_commit_not_cherry_pick(self):
        """Test finding original commit for non-cherry-pick."""
        with mock.patch('pickman.control.run_git') as mock_run_git:
            commit_msg = """Test commit subject

This is a normal commit without cherry-pick info.
"""
            mock_run_git.return_value = commit_msg

            orig = control.get_orig_commit('def456abc123')
            self.assertIsNone(orig)

    def test_check_commits_no_commits(self):
        """Test check_commits with empty commit list."""
        commits = []
        results = list(control.check_commits(commits, 10))
        self.assertEqual(len(results), 0)

    def test_check_commits_large_delta(self):
        """Test check_commits finding commits with large deltas."""
        commits = [('abc123', 'abc123d', 'Test commit subject')]

        with mock.patch('pickman.control.run_git') as mock_run_git:
            with mock.patch('pickman.control.get_orig_commit') as \
                    mock_find_orig:
                with mock.patch('pickman.control.parse_git_stat_output') as \
                        mock_parse:
                    with mock.patch('pickman.control.calc_ratio') as mock_calc:
                        # Mock responses
                        mock_run_git.side_effect = [
                            ['def456'],  # parents (single parent)
                            'orig_stat_output',  # original commit stats
                            'cherry_stat_output'  # cherry-pick commit stats
                        ]
                        mock_find_orig.return_value = 'def456original'
                        mock_parse.side_effect = [
                            control.GitStat(2, 15, 3, {'file1.c', 'file2.h'}),
                            control.GitStat(3, 30, 6,
                                            {'file1.c', 'file2.h', 'file3.c'})
                        ]
                        mock_calc.return_value = 0.5  # 50% delta

                        results = list(control.check_commits(commits, 10))
                        self.assertEqual(len(results), 1)

                        result = results[0]
                        self.assertEqual(result.chash, 'abc123')
                        self.assertEqual(result.orig_hash, 'def456original')
                        self.assertEqual(result.delta_ratio, 0.5)
                        self.assertIsNone(result.reason)

    def test_check_commits_normal_commit(self):
        """Test check_commits processing a normal commit."""
        commits = [('abc123', 'abc123d', 'Test commit subject')]

        with mock.patch('pickman.control.run_git') as mock_run_git:
            with mock.patch('pickman.control.get_orig_commit') as \
                    mock_find_orig:
                with mock.patch('pickman.control.parse_git_stat_output') as \
                        mock_parse:
                    with mock.patch('pickman.control.calc_ratio') as mock_calc:
                        # Mock responses
                        mock_run_git.side_effect = [
                            ['def456'],  # parents (single parent)
                            'orig_stat_output',  # original commit stats
                            'cherry_stat_output'  # cherry-pick commit stats
                        ]
                        mock_find_orig.return_value = 'def456original'
                        mock_parse.side_effect = [
                            control.GitStat(2, 15, 3, {'file1.c', 'file2.h'}),
                            control.GitStat(3, 30, 6,
                                            {'file1.c', 'file2.h', 'file3.c'})
                        ]
                        mock_calc.return_value = 0.1  # 10% delta (low)

                        results = list(control.check_commits(commits, 10))
                        self.assertEqual(len(results), 1)

                        result = results[0]
                        self.assertEqual(result.chash, 'abc123')
                        self.assertEqual(result.orig_hash, 'def456original')
                        self.assertEqual(result.subject, 'Test commit subject')
                        self.assertEqual(result.delta_ratio, 0.1)
                        self.assertIsNone(result.reason)

    def test_check_commits_merge_skip(self):
        """Test check_commits skips merge commits."""
        commits = [('abc123', 'abc123d', 'Merge branch feature')]

        with mock.patch('pickman.control.run_git') as mock_run_git:
            # Mock multiple parents (merge commit)
            mock_run_git.return_value = ['parent1', 'parent2']

            results = list(control.check_commits(commits, 10))
            self.assertEqual(len(results), 1)

            result = results[0]
            self.assertEqual(result.reason, 'merge_commit')

    def test_check_commits_small_commit_skip(self):
        """Test check_commits skips small commits."""
        commits = [('abc123', 'abc123d', 'Fix typo')]

        with mock.patch('pickman.control.run_git') as mock_run_git:
            with mock.patch('pickman.control.get_orig_commit') as \
                    mock_find_orig:
                with mock.patch('pickman.control.parse_git_stat_output') as \
                        mock_parse:
                    # Mock responses for small commit
                    mock_run_git.side_effect = [
                        ['def456'],  # single parent
                        'orig_stat_output',
                        'cherry_stat_output'
                    ]
                    mock_find_orig.return_value = 'def456original'
                    mock_parse.side_effect = [
                        # 3 total lines (< 10)
                        control.GitStat(1, 2, 1, {'file1.c'}),
                        control.GitStat(1, 2, 1, {'file1.c'})
                    ]

                    results = list(control.check_commits(commits, 10))
                    self.assertEqual(len(results), 1)

                    result = results[0]
                    self.assertEqual(result.reason, 'small_commit_3_lines')

    @mock.patch('pickman.control.command')
    @mock.patch('pickman.control.run_git')
    @mock.patch('tempfile.NamedTemporaryFile')
    @mock.patch('os.unlink')
    def test_show_commit_diff_with_colour(self, unused_unlink, mock_temp,
                                         mock_run_git, mock_command):
        """Test show_commit_diff with colour enabled."""
        # Mock temporary files
        mock_temp.side_effect = [
            mock.mock_open()(),  # orig file
            mock.mock_open()()   # cherry file
        ]
        mock_temp.return_value.__enter__.return_value.name = '/tmp/test.patch'

        # Mock git show outputs
        mock_run_git.side_effect = [
            'orig patch content',
            'cherry patch content'
        ]

        # Mock diff command output
        mock_command.output.return_value = 'diff output'

        # Test data
        res = control.CheckResult(
            chash='abc123',
            orig_hash='def456',
            subject='Test',
            delta_ratio=0.5,
            orig_stats=None,
            cherry_stats=None,
            reason=None
        )

        with terminal.capture():
            control.show_commit_diff(res, no_colour=False)

        # Verify git show was called for both commits
        expected_calls = [
            mock.call(['show', '--no-ext-diff', 'def456']),
            mock.call(['show', '--no-ext-diff', 'abc123'])
        ]
        mock_run_git.assert_has_calls(expected_calls)

        # Verify diff was called with colour
        mock_command.output.assert_called_once()
        args, kwargs = mock_command.output.call_args
        self.assertIn('--color=always', args)
        self.assertEqual(kwargs.get('raise_on_error'), False)

    @mock.patch('pickman.control.command')
    @mock.patch('pickman.control.run_git')
    @mock.patch('tempfile.NamedTemporaryFile')
    @mock.patch('os.unlink')
    def test_show_commit_diff_no_colour(self, unused_unlink, mock_temp,
                                       mock_run_git, mock_command):
        """Test show_commit_diff with colour disabled."""
        # Mock temporary files
        mock_temp.side_effect = [
            mock.mock_open()(),  # orig file
            mock.mock_open()()   # cherry file
        ]
        mock_temp.return_value.__enter__.return_value.name = '/tmp/test.patch'

        # Mock git show outputs
        mock_run_git.side_effect = [
            'orig patch content',
            'cherry patch content'
        ]

        # Mock diff command output
        mock_command.output.return_value = 'diff output'

        # Test data
        res = control.CheckResult(
            chash='abc123',
            orig_hash='def456',
            subject='Test',
            delta_ratio=0.5,
            orig_stats=None,
            cherry_stats=None,
            reason=None
        )

        with terminal.capture():
            control.show_commit_diff(res, no_colour=True)

        # Verify diff was called without colour
        mock_command.output.assert_called_once()
        args, kwargs = mock_command.output.call_args
        self.assertNotIn('--color=always', args)
        self.assertEqual(kwargs.get('raise_on_error'), False)


class TestFindApplied(unittest.TestCase):
    """Tests for finding commits which may already be applied"""

    def setUp(self):
        """Set up a repo whose master has some commits picked from upstream"""
        self.test_dir = tempfile.mkdtemp()
        self.orig_dir = os.getcwd()
        _git_init(self.test_dir)
        os.chdir(self.test_dir)
        self.count = 0
        self._commit('Prepare v2026.10-rc4')
        self._commit('pickman: Record cherry-pick of 1 commit from us/main',
                     '- 5508406582f Prepare v2026.10')
        self.plus = self._commit('dm: Fix a+b (c) [d]')
        self._commit('Use abc')
        _git(self.test_dir, 'update-ref', 'refs/remotes/ci/master', 'HEAD')

    def tearDown(self):
        """Remove the repo"""
        os.chdir(self.orig_dir)
        shutil.rmtree(self.test_dir)

    def _commit(self, subject, body=''):
        """Commit a change, returning its short hash"""
        self.count += 1
        tools.write_file(os.path.join(self.test_dir, 'a.c'), str(self.count),
                         binary=False)
        _git(self.test_dir, 'add', '-A')
        _git(self.test_dir, 'commit', '-q', '-m', subject + (
            f'\n\n{body}' if body else ''))
        return _git(self.test_dir, 'rev-parse', '--short', 'HEAD')

    @staticmethod
    def _upstream(subject, chash='5508406582f0123456789abcdef0123456789abc'):
        """Make an upstream commit to look for"""
        return control.CommitInfo(chash, chash[:11], subject, 'Author')

    def test_prefix(self):
        """Test that a longer subject on the branch is not a match"""
        self.assertIsNone(control.find_applied(
            self._upstream('Prepare v2026.10')))

    def test_record(self):
        """Test that a commit listing the subject in its body is not a match"""
        self.assertIsNone(control.find_applied(
            self._upstream('Record cherry-pick')))
        self.assertIsNone(control.find_applied(
            self._upstream('5508406582f Prepare v2026.10')))

    def test_special(self):
        """Test a subject with characters which are special in a regex"""
        self.assertEqual(self.plus, control.find_applied(
            self._upstream('dm: Fix a+b (c) [d]')))
        self.assertIsNone(control.find_applied(self._upstream('Use a.c')))

    def test_trailer(self):
        """Test that a cherry-pick line is preferred to the subject"""
        upstream = self._upstream('Use abc')
        picked = self._commit('Use abc, reworded',
                              f'(cherry picked from commit {upstream.hash})')
        self._commit('Use abc')
        _git(self.test_dir, 'update-ref', 'refs/remotes/ci/master', 'HEAD')
        self.assertEqual(picked, control.find_applied(upstream))

    def test_build_applied_map(self):
        """Test mapping the commits which may be applied"""
        prepare = self._upstream('Prepare v2026.10')
        plus = self._upstream('dm: Fix a+b (c) [d]', 'abc')
        tout.init(tout.INFO)
        with terminal.capture() as (out, _):
            self.assertEqual({'abc': self.plus},
                             control.build_applied_map([prepare, plus]))
        self.assertIn(f'abc may already be applied as {self.plus}: dm: Fix',
                      out.getvalue())
        self.assertIn('Found 1 potentially already applied', out.getvalue())

        # A failed search is taken as nothing found
        with mock.patch.object(control, 'run_git',
                               side_effect=command.CommandExc('bad', None)):
            self.assertEqual({}, control.build_applied_map([plus]))


class TestGetCommitsForPick(unittest.TestCase):
    """Tests for get_commits_for_pick function."""

    @mock.patch('pickman.control.run_git')
    def test_commit_range(self, mock_run_git):
        """Test parsing a commit range."""
        mock_run_git.return_value = (
            'aaa111|aaa111a|Author1|First commit\n'
            'bbb222|bbb222b|Author2|Second commit'
        )

        commits, err = control.get_commits_for_pick('abc123..def456')

        self.assertIsNone(err)
        self.assertEqual(len(commits), 2)
        self.assertEqual(commits[0].hash, 'aaa111')
        self.assertEqual(commits[0].chash, 'aaa111a')
        self.assertEqual(commits[0].subject, 'First commit')
        self.assertEqual(commits[1].hash, 'bbb222')
        mock_run_git.assert_called_with([
            'log', '--reverse', '--format=%H|%h|%an|%s', 'abc123..def456'
        ])

    @mock.patch('pickman.control.run_git')
    def test_commit_range_empty(self, mock_run_git):
        """Test empty commit range returns error."""
        mock_run_git.return_value = ''

        commits, err = control.get_commits_for_pick('abc123..abc123')

        self.assertEqual(commits, [])
        self.assertIn('No commits found', err)

    @mock.patch('pickman.control.run_git')
    def test_commit_range_invalid(self, mock_run_git):
        """Test invalid commit range returns error."""
        mock_run_git.side_effect = Exception('bad revision')

        commits, err = control.get_commits_for_pick('invalid..range')

        self.assertIsNone(commits)
        self.assertIn('Invalid commit range', err)

    @mock.patch('pickman.control.run_git')
    def test_single_commit_non_merge(self, mock_run_git):
        """Test single non-merge commit returns just that commit."""
        def git_handler(args):
            if 'rev-parse' in args:
                return 'parent123'  # Single parent = not a merge
            return 'abc123full|abc123|Author|Single commit'

        mock_run_git.side_effect = git_handler

        commits, err = control.get_commits_for_pick('abc123')

        self.assertIsNone(err)
        self.assertEqual(len(commits), 1)
        self.assertEqual(commits[0].hash, 'abc123full')
        self.assertEqual(commits[0].subject, 'Single commit')

    @mock.patch('pickman.control.run_git')
    def test_merge_commit(self, mock_run_git):
        """Test merge commit returns all child commits."""
        def git_handler(args):
            if 'rev-parse' in args:
                # Two parents = merge commit
                return 'parent1\nparent2'
            if '^parent1' in args:
                return (
                    'ccc333|ccc333c|Author1|Child commit 1\n'
                    'ddd444|ddd444d|Author2|Child commit 2'
                )
            return ''

        mock_run_git.side_effect = git_handler

        commits, err = control.get_commits_for_pick('merge123')

        self.assertIsNone(err)
        self.assertEqual(len(commits), 2)
        self.assertEqual(commits[0].hash, 'ccc333')
        self.assertEqual(commits[1].hash, 'ddd444')

    @mock.patch('pickman.control.run_git')
    def test_merge_commit_empty(self, mock_run_git):
        """Test merge commit with no children returns error."""
        def git_handler(args):
            if 'rev-parse' in args:
                return 'parent1\nparent2'
            return ''

        mock_run_git.side_effect = git_handler

        commits, err = control.get_commits_for_pick('merge123')

        self.assertEqual(commits, [])
        self.assertIn('No commits found in merge', err)

    @mock.patch('pickman.control.run_git')
    def test_invalid_single_commit(self, mock_run_git):
        """Test invalid single commit returns error."""
        mock_run_git.side_effect = Exception('unknown revision')

        commits, err = control.get_commits_for_pick('badcommit')

        self.assertIsNone(commits)
        self.assertIn('Invalid commit', err)

    @mock.patch('pickman.control.run_git')
    def test_subject_with_separator(self, mock_run_git):
        """Test commit subject containing pipe character."""
        mock_run_git.return_value = 'aaa111|aaa111a|Author|Subject|with|pipes'

        commits, err = control.get_commits_for_pick('abc..def')

        self.assertIsNone(err)
        self.assertEqual(commits[0].subject, 'Subject|with|pipes')


class TestParsePick(unittest.TestCase):
    """Tests for parsing pick command arguments."""

    def test_parse_pick_basic(self):
        """Test parsing basic pick command."""
        args = pickman.parse_args(['pick', 'abc123..def456'])
        self.assertEqual(args.cmd, 'pick')
        self.assertEqual(args.commits, 'abc123..def456')
        self.assertIsNone(args.branch)
        self.assertFalse(args.push)

    def test_parse_pick_with_branch(self):
        """Test parsing pick command with branch."""
        args = pickman.parse_args(['pick', 'abc123', '-b', 'my-branch'])
        self.assertEqual(args.commits, 'abc123')
        self.assertEqual(args.branch, 'my-branch')

    def test_parse_pick_with_push(self):
        """Test parsing pick command with push options."""
        args = pickman.parse_args([
            'pick', 'abc123..def456', '-p', '-r', 'origin', '-t', 'main'
        ])
        self.assertTrue(args.push)
        self.assertEqual(args.remote, 'origin')
        self.assertEqual(args.target, 'main')


class TestDoPick(unittest.TestCase):
    """Tests for do_pick function."""

    def setUp(self):
        """Set up test fixtures."""
        fd, self.db_path = tempfile.mkstemp(suffix='.db')
        os.close(fd)
        os.unlink(self.db_path)
        self.old_db_fname = control.DB_FNAME
        control.DB_FNAME = self.db_path
        database.Database.instances.clear()

        # The branches here are made up, so there is nothing to rewrite
        patcher = mock.patch.object(control, 'keep_version', return_value=[])
        patcher.start()
        self.addCleanup(patcher.stop)

    def tearDown(self):
        """Clean up test fixtures."""
        control.DB_FNAME = self.old_db_fname
        if os.path.exists(self.db_path):
            os.unlink(self.db_path)
        database.Database.instances.clear()

    def test_pick_error(self):
        """Test do_pick with invalid commit spec."""
        with terminal.capture():
            dbs = database.Database(self.db_path)
            dbs.start()

            args = argparse.Namespace(commits='invalid..range', branch=None,
                                      push=False)

            with mock.patch.object(control, 'get_commits_for_pick',
                                   return_value=(None, 'Invalid commit')):
                ret = control.do_pick(args, dbs)

            self.assertEqual(ret, 1)
            dbs.close()

    def test_pick_no_commits(self):
        """Test do_pick with empty commit range."""
        with terminal.capture():
            dbs = database.Database(self.db_path)
            dbs.start()

            args = argparse.Namespace(commits='abc..abc', branch=None,
                                      push=False)

            with mock.patch.object(control, 'get_commits_for_pick',
                                   return_value=([], None)):
                ret = control.do_pick(args, dbs)

            self.assertEqual(ret, 0)
            dbs.close()

    def test_pick_success(self):
        """Test do_pick with successful cherry-pick."""
        with terminal.capture():
            dbs = database.Database(self.db_path)
            dbs.start()

            commits = [control.CommitInfo('aaa111', 'aaa111a', 'Test commit',
                                          'Author')]
            args = argparse.Namespace(commits='abc..def', branch=None,
                                      push=False)

            with mock.patch.object(control, 'get_commits_for_pick',
                                   return_value=(commits, None)):
                with mock.patch.object(control, 'run_git',
                                       return_value='main'):
                    with mock.patch.object(control.agent, 'cherry_pick_commits',
                                           return_value=(True, 'log')):
                        ret = control.do_pick(args, dbs)

            self.assertEqual(ret, 0)
            dbs.close()

    def test_pick_with_custom_branch(self):
        """Test do_pick with custom branch name."""
        with terminal.capture():
            dbs = database.Database(self.db_path)
            dbs.start()

            commits = [control.CommitInfo('bbb222', 'bbb222b', 'Test commit',
                                          'Author')]
            args = argparse.Namespace(commits='abc..def', branch='my-branch',
                                      push=False)

            with mock.patch.object(control, 'get_commits_for_pick',
                                   return_value=(commits, None)):
                with mock.patch.object(control, 'run_git',
                                       return_value='main'):
                    with mock.patch.object(
                            control.agent, 'cherry_pick_commits',
                            return_value=(True, 'log')) as mock_agent:
                        ret = control.do_pick(args, dbs)

            # Verify agent was called with correct branch name
            call_args = mock_agent.call_args
            self.assertEqual(call_args[0][2], 'my-branch')
            self.assertEqual(ret, 0)
            dbs.close()

    def test_pick_with_push(self):
        """Test do_pick with push enabled."""
        with terminal.capture():
            dbs = database.Database(self.db_path)
            dbs.start()

            commits = [control.CommitInfo('ccc333', 'ccc333c', 'Test commit',
                                          'Author')]
            args = argparse.Namespace(commits='abc..def', branch=None,
                                      push=True, remote='origin', target='main')

            with mock.patch.object(control, 'get_commits_for_pick',
                                   return_value=(commits, None)):
                with mock.patch.object(control, 'run_git',
                                       return_value='main'):
                    with mock.patch.object(control.agent, 'cherry_pick_commits',
                                           return_value=(True, 'log')):
                        with mock.patch.object(gitlab, 'push_and_create_mr',
                                               return_value='https://mr/url'):
                            ret = control.do_pick(args, dbs)

            self.assertEqual(ret, 0)
            dbs.close()

    def test_pick_agent_fails(self):
        """Test do_pick when agent fails."""
        with terminal.capture():
            dbs = database.Database(self.db_path)
            dbs.start()

            commits = [control.CommitInfo('ddd444', 'ddd444d', 'Test commit',
                                          'Author')]
            args = argparse.Namespace(commits='abc..def', branch=None,
                                      push=False)

            with mock.patch.object(control, 'get_commits_for_pick',
                                   return_value=(commits, None)):
                with mock.patch.object(control, 'run_git',
                                       return_value='main'):
                    with mock.patch.object(control.agent, 'cherry_pick_commits',
                                           return_value=(False, 'error log')):
                        ret = control.do_pick(args, dbs)

            self.assertEqual(ret, 1)
            dbs.close()

    def test_pick_agent_aborts(self):
        """Test do_pick when agent aborts and branch doesn't exist."""
        with terminal.capture():
            dbs = database.Database(self.db_path)
            dbs.start()

            commits = [control.CommitInfo('eee555', 'eee555e', 'Test commit',
                                          'Author')]
            args = argparse.Namespace(commits='abc..def', branch=None,
                                      push=False)

            def run_git_handler(args):
                if 'branch' in args and '--list' in args:
                    return ''  # Branch doesn't exist
                return 'main'

            with mock.patch.object(control, 'get_commits_for_pick',
                                   return_value=(commits, None)):
                with mock.patch.object(control, 'run_git',
                                       side_effect=run_git_handler):
                    with mock.patch.object(control.agent, 'cherry_pick_commits',
                                           return_value=(True, 'aborted')):
                        ret = control.do_pick(args, dbs)

            self.assertEqual(ret, 1)
            dbs.close()


class TestPickmanMrPipelineFields(unittest.TestCase):
    """Tests for PickmanMr pipeline fields."""

    def test_defaults_none(self):
        """Test that pipeline fields default to None"""
        pmr = gitlab.PickmanMr(
            iid=1,
            title='[pickman] Test',
            web_url='https://example.com/mr/1',
            source_branch='cherry-test',
            description='Test',
        )
        self.assertIsNone(pmr.pipeline_status)
        self.assertIsNone(pmr.pipeline_id)
        self.assertIsNone(pmr.sha)

    def test_with_pipeline(self):
        """Test creating PickmanMr with pipeline fields"""
        pmr = gitlab.PickmanMr(
            iid=1,
            title='[pickman] Test',
            web_url='https://example.com/mr/1',
            source_branch='cherry-test',
            description='Test',
            pipeline_status='failed',
            pipeline_id=42,
        )
        self.assertEqual(pmr.pipeline_status, 'failed')
        self.assertEqual(pmr.pipeline_id, 42)


class TestGetFailedJobs(unittest.TestCase):
    """Tests for get_failed_jobs function."""

    def _make_mock_job(self, job_id, name, stage, web_url, trace_bytes):
        """Helper to create a mock job object"""
        job = mock.MagicMock()
        job.id = job_id
        job.name = name
        job.stage = stage
        job.web_url = web_url
        return job

    @mock.patch.object(gitlab, 'get_remote_url',
                       return_value=TEST_SSH_URL)
    @mock.patch.object(gitlab, 'get_token', return_value='test-token')
    @mock.patch.object(gitlab, 'AVAILABLE', True)
    def test_success(self, _mock_token, _mock_url):
        """Test successful retrieval of failed jobs"""
        mock_job = self._make_mock_job(
            1, 'build:sandbox', 'build', 'https://gitlab.com/job/1',
            b'line1\nline2\nerror: build failed\n')

        mock_full_job = mock.MagicMock()
        mock_full_job.trace.return_value = b'line1\nline2\nerror: build failed\n'

        mock_pipeline = mock.MagicMock()
        mock_pipeline.jobs.list.return_value = [mock_job]

        mock_project = mock.MagicMock()
        mock_project.pipelines.get.return_value = mock_pipeline
        mock_project.jobs.get.return_value = mock_full_job

        mock_glab = mock.MagicMock()
        mock_glab.projects.get.return_value = mock_project

        with mock.patch('gitlab.Gitlab', return_value=mock_glab):
            with terminal.capture():
                result = gitlab.get_failed_jobs('ci', 100)

        self.assertIsNotNone(result)
        self.assertEqual(len(result), 1)
        self.assertEqual(result[0].name, 'build:sandbox')
        self.assertEqual(result[0].stage, 'build')
        self.assertIn('error: build failed', result[0].log_tail)

    @mock.patch.object(gitlab, 'get_remote_url',
                       return_value=TEST_SSH_URL)
    @mock.patch.object(gitlab, 'get_token', return_value='test-token')
    @mock.patch.object(gitlab, 'AVAILABLE', True)
    def test_empty(self, _mock_token, _mock_url):
        """Test when no failed jobs exist"""
        mock_pipeline = mock.MagicMock()
        mock_pipeline.jobs.list.return_value = []

        mock_project = mock.MagicMock()
        mock_project.pipelines.get.return_value = mock_pipeline

        mock_glab = mock.MagicMock()
        mock_glab.projects.get.return_value = mock_project

        with mock.patch('gitlab.Gitlab', return_value=mock_glab):
            with terminal.capture():
                result = gitlab.get_failed_jobs('ci', 100)

        self.assertIsNotNone(result)
        self.assertEqual(len(result), 0)

    @mock.patch.object(gitlab, 'get_remote_url',
                       return_value=TEST_SSH_URL)
    @mock.patch.object(gitlab, 'get_token', return_value='test-token')
    @mock.patch.object(gitlab, 'AVAILABLE', True)
    def test_log_truncation(self, _mock_token, _mock_url):
        """Test that log output is truncated to max_log_lines"""
        # Create a trace with 500 lines
        trace_lines = [f'line {i}' for i in range(500)]
        trace_bytes = '\n'.join(trace_lines).encode()

        mock_job = self._make_mock_job(
            1, 'test:sandbox', 'test', 'https://gitlab.com/job/1',
            trace_bytes)

        mock_full_job = mock.MagicMock()
        mock_full_job.trace.return_value = trace_bytes

        mock_pipeline = mock.MagicMock()
        mock_pipeline.jobs.list.return_value = [mock_job]

        mock_project = mock.MagicMock()
        mock_project.pipelines.get.return_value = mock_pipeline
        mock_project.jobs.get.return_value = mock_full_job

        mock_glab = mock.MagicMock()
        mock_glab.projects.get.return_value = mock_project

        with mock.patch('gitlab.Gitlab', return_value=mock_glab):
            with terminal.capture():
                result = gitlab.get_failed_jobs('ci', 100, max_log_lines=50)

        self.assertEqual(len(result), 1)
        # Should only have last 50 lines
        log_lines = result[0].log_tail.splitlines()
        self.assertEqual(len(log_lines), 50)
        self.assertIn('line 499', result[0].log_tail)


    @mock.patch.object(gitlab, 'get_remote_url',
                       return_value=TEST_SSH_URL)
    @mock.patch.object(gitlab, 'get_token', return_value='test-token')
    @mock.patch.object(gitlab, 'AVAILABLE', True)
    def test_null_bytes_stripped(self, _mock_token, _mock_url):
        """Test that null bytes in job logs are stripped"""
        trace_bytes = b'before\x00after\nline2\x00end\n'

        mock_job = self._make_mock_job(
            1, 'build:sandbox', 'build', 'https://gitlab.com/job/1',
            trace_bytes)

        mock_full_job = mock.MagicMock()
        mock_full_job.trace.return_value = trace_bytes

        mock_pipeline = mock.MagicMock()
        mock_pipeline.jobs.list.return_value = [mock_job]

        mock_project = mock.MagicMock()
        mock_project.pipelines.get.return_value = mock_pipeline
        mock_project.jobs.get.return_value = mock_full_job

        mock_glab = mock.MagicMock()
        mock_glab.projects.get.return_value = mock_project

        with mock.patch('gitlab.Gitlab', return_value=mock_glab):
            with terminal.capture():
                result = gitlab.get_failed_jobs('ci', 100)

        self.assertEqual(len(result), 1)
        self.assertNotIn('\0', result[0].log_tail)
        self.assertIn('beforeafter', result[0].log_tail)
        self.assertIn('line2end', result[0].log_tail)


class TestBuildPipelineFixPrompt(unittest.TestCase):
    """Tests for build_pipeline_fix_prompt function."""

    def setUp(self):
        """Set up temp directory for log files."""
        self.tmp_dir = tempfile.mkdtemp(prefix='pickman-test-')

    def tearDown(self):
        """Remove temp directory."""
        import shutil

        shutil.rmtree(self.tmp_dir, ignore_errors=True)

    def test_single_job(self):
        """Test prompt with a single failed job"""
        failed_jobs = [
            gitlab.FailedJob(
                id=1, name='build:sandbox', stage='build',
                web_url='https://gitlab.com/job/1',
                log_tail='error: undefined reference'),
        ]
        prompt, task_desc = agent.build_pipeline_fix_prompt(
            42, 'cherry-abc123', failed_jobs, 'ci', 'master',
            'Test MR desc', 1, tempdir=self.tmp_dir)

        self.assertIn('!42', prompt)
        self.assertIn('cherry-abc123', prompt)
        self.assertIn('build:sandbox', prompt)
        self.assertIn('attempt 1', prompt)
        self.assertIn('cherry-abc123-fix1', prompt)
        self.assertIn('1 failed', task_desc)

        # Log tail should be in the temp file, not in the prompt
        log_path = os.path.join(self.tmp_dir, 'job-1-build_sandbox.log')
        self.assertTrue(os.path.exists(log_path))
        with open(log_path, encoding='utf-8') as inf:
            self.assertEqual(inf.read(), 'error: undefined reference')
        self.assertIn(log_path, prompt)

    def test_multiple_jobs(self):
        """Test prompt with multiple failed jobs"""
        failed_jobs = [
            gitlab.FailedJob(
                id=1, name='build:sandbox', stage='build',
                web_url='https://gitlab.com/job/1',
                log_tail='build error'),
            gitlab.FailedJob(
                id=2, name='test:dm', stage='test',
                web_url='https://gitlab.com/job/2',
                log_tail='test failure'),
        ]
        prompt, task_desc = agent.build_pipeline_fix_prompt(
            42, 'cherry-abc123', failed_jobs, 'ci', 'master', '', 1,
            tempdir=self.tmp_dir)

        self.assertIn('build:sandbox', prompt)
        self.assertIn('test:dm', prompt)
        self.assertIn('2 failed', task_desc)

        # Both log files should exist
        self.assertTrue(os.path.exists(
            os.path.join(self.tmp_dir, 'job-1-build_sandbox.log')))
        self.assertTrue(os.path.exists(
            os.path.join(self.tmp_dir, 'job-2-test_dm.log')))

    def test_attempt_number(self):
        """Test that attempt number is reflected in prompt"""
        failed_jobs = [
            gitlab.FailedJob(
                id=1, name='build', stage='build',
                web_url='https://gitlab.com/job/1',
                log_tail='error'),
        ]
        prompt, task_desc = agent.build_pipeline_fix_prompt(
            42, 'cherry-abc123', failed_jobs, 'ci', 'master', '', 3,
            tempdir=self.tmp_dir)

        self.assertIn('attempt 3', prompt)
        self.assertIn('cherry-abc123-fix3', prompt)
        self.assertIn('attempt 3', task_desc)

    def test_uses_um_build(self):
        """Test that prompt uses 'um build sandbox' for sandbox"""
        failed_jobs = [
            gitlab.FailedJob(
                id=1, name='build:sandbox', stage='build',
                web_url='https://gitlab.com/job/1',
                log_tail='error'),
        ]
        prompt, _ = agent.build_pipeline_fix_prompt(
            42, 'cherry-abc123', failed_jobs, 'ci', 'master', '', 1,
            tempdir=self.tmp_dir)

        self.assertIn('um build sandbox', prompt)

    def test_extracts_board_names(self):
        """Test that board names are extracted from job names"""
        failed_jobs = [
            gitlab.FailedJob(
                id=1, name='build:imx8mm_venice', stage='build',
                web_url='https://gitlab.com/job/1',
                log_tail='error'),
            gitlab.FailedJob(
                id=2, name='build:rpi_4', stage='build',
                web_url='https://gitlab.com/job/2',
                log_tail='error'),
        ]
        prompt, _ = agent.build_pipeline_fix_prompt(
            42, 'cherry-abc123', failed_jobs, 'ci', 'master', '', 1,
            tempdir=self.tmp_dir)

        # Should include both boards plus sandbox in the buildman command
        self.assertIn('buildman', prompt)
        self.assertIn('imx8mm_venice', prompt)
        self.assertIn('rpi_4', prompt)
        self.assertIn('sandbox', prompt)

    def test_buildman_for_multiple_boards(self):
        """Test that buildman is used for building multiple boards"""
        failed_jobs = [
            gitlab.FailedJob(
                id=1, name='build:coral', stage='build',
                web_url='https://gitlab.com/job/1',
                log_tail='error'),
        ]
        prompt, _ = agent.build_pipeline_fix_prompt(
            42, 'cherry-abc123', failed_jobs, 'ci', 'master', '', 1,
            tempdir=self.tmp_dir)

        self.assertIn('buildman -o /tmp/pickman', prompt)
        self.assertIn('coral', prompt)

    def test_large_logs_stay_under_limit(self):
        """Test that large log tails are written to files, keeping the
        prompt well under the Linux MAX_ARG_STRLEN limit (128 KB)."""
        # Create 5 jobs with 200-line logs (~120 bytes per line)
        big_log = '\n'.join(f'line {i}: ' + 'x' * 100 for i in range(200))
        failed_jobs = [
            gitlab.FailedJob(
                id=i, name=f'build:board{i}', stage='build',
                web_url=f'https://gitlab.com/job/{i}',
                log_tail=big_log)
            for i in range(5)
        ]
        prompt, _ = agent.build_pipeline_fix_prompt(
            42, 'cherry-abc123', failed_jobs, 'ci', 'master',
            'x' * 50000, 1, tempdir=self.tmp_dir)

        # Prompt should be well under 128 KB (the logs are in files)
        self.assertLess(len(prompt), 128 * 1024)

        # All 5 log files plus mr-description should exist
        log_files = [f for f in os.listdir(self.tmp_dir)
                     if f.startswith('job-')]
        self.assertEqual(len(log_files), 5)
        self.assertTrue(os.path.exists(
            os.path.join(self.tmp_dir, 'mr-description.txt')))

    def test_no_tempdir_embeds_inline(self):
        """Test legacy behaviour when tempdir is None"""
        failed_jobs = [
            gitlab.FailedJob(
                id=1, name='build:sandbox', stage='build',
                web_url='https://gitlab.com/job/1',
                log_tail='error: undefined reference'),
        ]
        prompt, _ = agent.build_pipeline_fix_prompt(
            42, 'cherry-abc123', failed_jobs, 'ci', 'master',
            'Test MR desc', 1)

        self.assertIn('error: undefined reference', prompt)
        self.assertIn('Test MR desc', prompt)

    def test_small_mr_desc_stays_inline(self):
        """Test that a small MR description is kept inline"""
        failed_jobs = [
            gitlab.FailedJob(
                id=1, name='build:sandbox', stage='build',
                web_url='https://gitlab.com/job/1',
                log_tail='error'),
        ]
        prompt, _ = agent.build_pipeline_fix_prompt(
            42, 'cherry-abc123', failed_jobs, 'ci', 'master',
            'Short desc', 1, tempdir=self.tmp_dir)

        self.assertIn('Short desc', prompt)
        self.assertFalse(os.path.exists(
            os.path.join(self.tmp_dir, 'mr-description.txt')))


class PipelineFailures(unittest.TestCase):
    """Base class for tests of process_pipeline_failures()"""

    def setUp(self):
        """Set up test fixtures."""
        fd, self.db_path = tempfile.mkstemp(suffix='.db')
        os.close(fd)
        os.unlink(self.db_path)

        # By default, one job fails and only in this MR; tests can override
        for name, value in (('get_failed_jobs', self._failed('build')),
                            ('get_shared_failures', {})):
            patcher = mock.patch.object(gitlab, name, return_value=value)
            patcher.start()
            self.addCleanup(patcher.stop)

    def tearDown(self):
        """Clean up test fixtures."""
        if os.path.exists(self.db_path):
            os.unlink(self.db_path)
        database.Database.instances.clear()

    def _make_mr(self, iid=1, pipeline_status='failed', pipeline_id=100,
                 needs_rebase=False, has_conflicts=False):
        """Helper to create a PickmanMr with pipeline fields"""
        return gitlab.PickmanMr(
            iid=iid,
            title=f'[pickman] Test MR {iid}',
            web_url=f'https://gitlab.com/mr/{iid}',
            source_branch=f'cherry-test-{iid}',
            description='Test description',
            has_conflicts=has_conflicts,
            needs_rebase=needs_rebase,
            pipeline_status=pipeline_status,
            pipeline_id=pipeline_id,
        )

    @staticmethod
    def _failed(*names):
        """Build FailedJob tuples with the given names"""
        return [gitlab.FailedJob(id=i, name=name, stage='test',
                                 web_url=f'https://gitlab.com/job/{i}',
                                 log_tail='error')
                for i, name in enumerate(names)]


class TestProcessPipelineFailures(PipelineFailures):
    """Tests for process_pipeline_failures function."""

    def test_skips_running(self):
        """Test that running pipelines are skipped"""
        with terminal.capture():
            dbs = database.Database(self.db_path)
            dbs.start()

            mrs = [self._make_mr(pipeline_status='running')]
            with mock.patch.object(control, 'run_git'):
                result = control.process_pipeline_failures(
                    'ci', mrs, dbs, 'master', 3)

            self.assertEqual(result, 0)
            dbs.close()

    def test_skips_success(self):
        """Test that successful pipelines are skipped"""
        with terminal.capture():
            dbs = database.Database(self.db_path)
            dbs.start()

            mrs = [self._make_mr(pipeline_status='success')]
            with mock.patch.object(control, 'run_git'):
                result = control.process_pipeline_failures(
                    'ci', mrs, dbs, 'master', 3)

            self.assertEqual(result, 0)
            dbs.close()

    def test_skips_already_processed(self):
        """Test that already-processed pipelines are skipped"""
        with terminal.capture():
            dbs = database.Database(self.db_path)
            dbs.start()

            # Pre-record this pipeline
            dbs.pfix_add(1, 100, 1, 'success')
            dbs.commit()

            mrs = [self._make_mr()]
            with mock.patch.object(control, 'run_git'):
                result = control.process_pipeline_failures(
                    'ci', mrs, dbs, 'master', 3)

            self.assertEqual(result, 0)
            dbs.close()

    def test_respects_retry_limit(self):
        """Test that retry limit is respected"""
        with terminal.capture():
            dbs = database.Database(self.db_path)
            dbs.start()

            # Pre-record 3 attempts with different pipeline IDs
            dbs.pfix_add(1, 10, 1, 'failure')
            dbs.pfix_add(1, 20, 2, 'failure')
            dbs.pfix_add(1, 30, 3, 'failure')
            dbs.commit()

            mrs = [self._make_mr(pipeline_id=40)]
            with mock.patch.object(control, 'run_git'):
                with mock.patch.object(gitlab, 'reply_to_mr',
                                       return_value=True):
                    result = control.process_pipeline_failures(
                        'ci', mrs, dbs, 'master', 3)

            # Should have been processed (comment posted) but not fixed
            self.assertEqual(result, 0)
            dbs.close()

    def test_posts_comment_at_limit(self):
        """Test that a comment is posted when retry limit is reached"""
        with terminal.capture():
            dbs = database.Database(self.db_path)
            dbs.start()

            # Pre-record 3 attempts
            dbs.pfix_add(1, 10, 1, 'failure')
            dbs.pfix_add(1, 20, 2, 'failure')
            dbs.pfix_add(1, 30, 3, 'failure')
            dbs.commit()

            mrs = [self._make_mr(pipeline_id=40)]
            with mock.patch.object(control, 'run_git'):
                with mock.patch.object(gitlab, 'reply_to_mr',
                                       return_value=True) as mock_reply:
                    control.process_pipeline_failures(
                        'ci', mrs, dbs, 'master', 3)

            mock_reply.assert_called_once()
            call_args = mock_reply.call_args
            self.assertIn('retry limit', call_args[0][2])
            dbs.close()

    def test_processes_failed(self):
        """Test processing a failed pipeline"""
        with terminal.capture():
            dbs = database.Database(self.db_path)
            dbs.start()

            failed_jobs = [
                gitlab.FailedJob(id=1, name='build', stage='build',
                                 web_url='https://gitlab.com/job/1',
                                 log_tail='error'),
            ]
            mrs = [self._make_mr()]

            with mock.patch.object(control, 'run_git'):
                with mock.patch.object(gitlab, 'get_failed_jobs',
                                       return_value=failed_jobs), \
                     mock.patch.object(gitlab, 'get_shared_failures',
                                       return_value={}), \
                     mock.patch.object(gitlab, 'get_pipeline_jobs',
                                       return_value=None):
                    with mock.patch.object(agent, 'fix_pipeline',
                                           return_value=(True, 'Fixed it')):
                        with mock.patch.object(
                                gitlab, 'push_branch',
                                return_value=True) as mock_push:
                            with mock.patch.object(gitlab, 'update_mr_desc',
                                                   return_value=True):
                                with mock.patch.object(
                                        gitlab, 'reply_to_mr',
                                        return_value=True) as mock_reply:
                                    with mock.patch.object(
                                            control,
                                            'update_history_pipeline_fix'):
                                        result = \
                                            control.process_pipeline_failures(
                                                'ci', mrs, dbs, 'master', 3)

            self.assertEqual(result, 1)
            # Should be recorded in database
            self.assertTrue(dbs.pfix_has(1, 100))
            # Should push the branch
            mock_push.assert_called_once_with(
                'ci', 'cherry-test-1', force=True, skip_ci=False)
            # Should post a comment on the MR
            mock_reply.assert_called_once()
            reply_msg = mock_reply.call_args[0][2]
            self.assertIn('Fixed it', reply_msg)
            self.assertIn('build', reply_msg)
            dbs.close()

    def _fix(self, push_error=None, changed=True, rebase=False):
        """Process a failed pipeline, with the agent reporting success

        Args:
            push_error (Exception): Error for the push to raise, or None
            changed (bool): True if the agent leaves the branch changed
            rebase (bool): True if the branch needs rebasing first

        Returns:
            tuple:
                int: Result of process_pipeline_failures()
                list: Git commands, with 'agent', 'history' and 'push' where
                    the agent runs, the history is updated and the branch is
                    pushed
                Namespace: Mocks for the replies to the MR ('reply'), the
                    history update ('history') and the push ('push'), with
                    the pipeline's fix 'status' and the attempt 'count'
        """
        calls = []

        def run_git(args):
            calls.append(args)
            if args == ['rev-parse', 'HEAD']:
                return 'before'
            return 'a.c' if changed and args[0] == 'diff' else ''

        def fix_pipeline(*_args, **_kwargs):
            calls.append('agent')
            return True, 'Nothing to change'

        def history(*_args):
            calls.append('history')

        def push(*_args, **_kwargs):
            calls.append('push')
            if push_error:
                raise push_error

        with terminal.capture():
            dbs = database.Database(self.db_path)
            dbs.start()
            with mock.patch.object(control, 'run_git', side_effect=run_git), \
                 mock.patch.object(gitlab, 'get_failed_jobs',
                                   return_value=self._failed('build')), \
                 mock.patch.object(gitlab, 'get_shared_failures',
                                   return_value={}), \
                 mock.patch.object(gitlab, 'get_pipeline_jobs',
                                   return_value=None), \
                 mock.patch.object(agent, 'fix_pipeline',
                                   side_effect=fix_pipeline), \
                 mock.patch.object(gitlab, 'push_branch',
                                   side_effect=push) as push_mock, \
                 mock.patch.object(gitlab, 'update_mr_desc'), \
                 mock.patch.object(gitlab, 'reply_to_mr') as reply, \
                 mock.patch.object(control, '_abort_in_progress'), \
                 mock.patch.object(control, 'update_history_pipeline_fix',
                                   side_effect=history) as history_mock, \
                 mock.patch.object(control, 'rebase_onto',
                                   return_value=(True, [])):
                result = control.process_pipeline_failures(
                    'ci', [self._make_mr(needs_rebase=rebase)], dbs,
                    'master', 3)
            out = argparse.Namespace(reply=reply, history=history_mock,
                                     push=push_mock,
                                     status=dbs.pfix_status(1, 100),
                                     count=dbs.pfix_count(1))
            dbs.close()
        return result, calls, out

    def test_fix_checks_out_branch(self):
        """Test that the branch is checked out before the agent runs"""
        result, calls, out = self._fix()
        self.assertEqual(1, result)
        self.assertEqual('success', out.status)
        out.push.assert_called_once()

        # The agent need not check out the branch itself
        self.assertLess(calls.index(['checkout', 'cherry-test-1']),
                        calls.index('agent'))
        out.history.assert_called_once()

        # The push must take the history entry with it
        self.assertLess(calls.index('history'), calls.index('push'))

    def test_fix_push_fails(self):
        """Test that a fix which cannot be pushed does not stop pickman"""
        result, _, out = self._fix(command.CommandExc(
            "Error running 'git push https://token@host'", None))
        self.assertEqual(1, result)
        out.push.assert_called_once()
        out.history.assert_called_once()
        out.reply.assert_called_once_with(
            'ci', 1, 'Cannot push the fix from attempt 1 to the branch. '
            "Please check the branch; pickman's log has the error.")

    def test_fix_no_change(self):
        """Test that a fix which changes nothing does not rerun the jobs"""
        result, calls, out = self._fix(changed=False)
        self.assertEqual(1, result)

        # Running the same code again would just retry the jobs
        out.push.assert_not_called()
        out.history.assert_not_called()
        self.assertIn(['diff', '--name-only', 'before', 'HEAD', '--', '.',
                       ':!.pickman-history'], calls)

        # It is dealt with, so a rebase need not wait, and counts as an
        # attempt, since the agent ran
        self.assertEqual('no_change', out.status)
        self.assertEqual(1, out.count)
        out.reply.assert_called_once()
        msg = out.reply.call_args[0][2]
        self.assertIn('Pipeline fix (attempt 1): the agent made no change, '
                      'so the failed jobs are not run again', msg)
        self.assertIn('Nothing to change', msg)
        self.assertNotIn('left out', msg)
        self.assertNotIn('rebased', msg)

    def test_fix_no_change_rebased(self):
        """Test that a rebase is not pushed by itself after a fix"""
        result, calls, out = self._fix(changed=False, rebase=True)
        self.assertEqual(1, result)

        # The rebase brings in the target's changes, but the agent's change
        # is the one which counts, so it is compared with the rebased branch
        self.assertLess(calls.index(['rev-parse', 'HEAD']),
                        calls.index('agent'))
        self.assertIn(['diff', '--name-only', 'before', 'HEAD', '--', '.',
                       ':!.pickman-history'], calls)

        # Pushing the rebase would just run the failed jobs again
        out.push.assert_not_called()
        self.assertEqual('no_change', out.status)
        msg = out.reply.call_args[0][2]
        self.assertIn('the failed jobs are not run again. Nor is the branch '
                      'rebased, since pushing the rebase by itself would run '
                      'them again too. Its diagnosis:', msg)

    def test_no_change_long(self):
        """Test that the end of a long diagnosis is posted, where it ends"""
        merge_req = self._make_mr()
        log = 'Looking around\n\n' + 'x' * 3000 + '\n\nIt is a lab timeout'
        with terminal.capture():
            dbs = database.Database(self.db_path)
            dbs.start()
            with mock.patch.object(gitlab, 'reply_to_mr') as reply:
                control._report_no_change('ci', merge_req, dbs, 1, log, '',
                                          False)
            dbs.close()
        msg = reply.call_args[0][2]
        self.assertIn('Its diagnosis:\n\n(The start of the output is left '
                      'out)\n\nIt is a lab timeout', msg)
        self.assertNotIn('Looking around', msg)
        self.assertNotIn('x', msg.split('left out')[1])

        # Without a paragraph break, it is just the last characters
        with mock.patch.object(gitlab, 'reply_to_mr') as reply:
            control._report_no_change('ci', merge_req, mock.Mock(), 1,
                                      'a' + 'y' * 2500, '', False)
        msg = reply.call_args[0][2]
        self.assertIn('left out)\n\n' + 'y' * control.DIAGNOSIS_LEN, msg)

    def test_fix_changes_branch(self):
        """Test comparing the fix with the commit the agent starts from"""
        with mock.patch.object(control, 'run_git',
                               return_value='') as run_git:
            self.assertFalse(control._fix_changes_branch('abc'))
        run_git.assert_called_once_with(
            ['diff', '--name-only', 'abc', 'HEAD', '--', '.',
             ':!.pickman-history'])
        with mock.patch.object(control, 'run_git', return_value='a.c\n'):
            self.assertTrue(control._fix_changes_branch('abc'))

    def test_skips_skipped_mr(self):
        """Test that MRs without pipeline_id are skipped"""
        with terminal.capture():
            dbs = database.Database(self.db_path)
            dbs.start()

            mrs = [self._make_mr(pipeline_id=None)]
            with mock.patch.object(control, 'run_git'):
                result = control.process_pipeline_failures(
                    'ci', mrs, dbs, 'master', 3)

            self.assertEqual(result, 0)
            dbs.close()

    def test_rebases_before_fix(self):
        """Test that the rebase is part of the fix attempt, not pushed alone"""
        with terminal.capture():
            dbs = database.Database(self.db_path)
            dbs.start()

            mrs = [self._make_mr(needs_rebase=True)]
            with mock.patch.object(control, 'run_git'), \
                 mock.patch.object(control, 'rebase_onto',
                                   return_value=(True, [])) as rebase, \
                 mock.patch.object(control, 'checkout_mr_branch') as checkout, \
                 mock.patch.object(gitlab, 'push_branch') as mock_push, \
                 mock.patch.object(gitlab, 'reply_to_mr'), \
                 mock.patch.object(control, '_abort_in_progress'), \
                 mock.patch.object(agent, 'fix_pipeline',
                                   return_value=(False, 'No')) as mock_fix:
                result = control.process_pipeline_failures(
                    'ci', mrs, dbs, 'master', 3)

            self.assertEqual(result, 1)
            rebase.assert_called_once_with('ci/master')

            # The rebased branch is checked out once, for the rebase
            checkout.assert_called_once_with('ci', 'cherry-test-1')
            mock_push.assert_not_called()
            self.assertTrue(mock_fix.call_args.kwargs['rebased'])

            # The rebase and the fix are a single attempt
            self.assertEqual(1, dbs.pfix_count(1))
            dbs.close()

    def test_no_rebase_after_limit(self):
        """Test that a branch is not rebased once the retry limit is reached"""
        with terminal.capture():
            dbs = database.Database(self.db_path)
            dbs.start()
            for pipeline_id in range(3):
                dbs.pfix_add(1, pipeline_id, pipeline_id + 1, 'failure')

            mrs = [self._make_mr(needs_rebase=True)]
            with mock.patch.object(control, 'run_git'), \
                 mock.patch.object(control, 'rebase_onto') as rebase, \
                 mock.patch.object(gitlab, 'push_branch') as mock_push, \
                 mock.patch.object(gitlab, 'reply_to_mr') as reply, \
                 mock.patch.object(agent, 'fix_pipeline') as mock_fix:
                result = control.process_pipeline_failures(
                    'ci', mrs, dbs, 'master', 3)

            self.assertEqual(result, 0)
            rebase.assert_not_called()
            mock_push.assert_not_called()
            mock_fix.assert_not_called()
            self.assertIn('reached retry limit', reply.call_args[0][2])
            dbs.close()

    def _recreate_subtree(self, pulled):
        """Process a failed subtree MR which needs a rebase

        Args:
            pulled (bool): Whether pulling the subtree update succeeds

        Returns:
            tuple: (result, git_calls, mock for pushes, mock for the fixer,
                mock for replies)
        """
        git_calls = []

        def run_git(args):
            git_calls.append(args)
            return ''

        mrs = [self._make_mr(needs_rebase=True)._replace(title=(
            "[pickman] Subtree merge tag 'v7.2-dts' of dts repo [1] "
            'into dts/upstream'))]
        with terminal.capture():
            dbs = database.Database(self.db_path)
            dbs.start()
            with mock.patch.object(control, 'run_git', side_effect=run_git), \
                 mock.patch.object(control, '_subtree_run_update',
                                   return_value=control.SUBTREE_OK if pulled
                                   else control.SUBTREE_FAIL) as pull, \
                 mock.patch.object(gitlab, 'push_branch') as push, \
                 mock.patch.object(gitlab, 'reply_to_mr',
                                   return_value=True) as reply, \
                 mock.patch.object(control, '_abort_in_progress'), \
                 mock.patch.object(agent, 'fix_pipeline',
                                   return_value=(False, 'No')) as fix:
                result = control.process_pipeline_failures(
                    'ci', mrs, dbs, 'master', 3)
            pull.assert_called_once_with('dts', 'v7.2-dts')

            # Either way, the pipeline is dealt with
            self.assertTrue(dbs.pfix_has(1, 100))
            dbs.close()
        return result, git_calls, push, fix, reply

    def test_recreates_subtree(self):
        """Test that a subtree update is pulled again rather than rebased"""
        result, git_calls, push, fix, _ = self._recreate_subtree(True)
        self.assertEqual(1, result)
        self.assertIn(['checkout', '-B', 'cherry-test-1', 'ci/master'],
                      git_calls)
        self.assertFalse([a for a in git_calls if 'rebase' in a])
        push.assert_not_called()
        self.assertTrue(fix.call_args.kwargs['rebased'])

    def test_recreate_subtree_fails(self):
        """Test that nothing is pushed if the subtree update fails"""
        result, _, push, fix, reply = self._recreate_subtree(False)
        self.assertEqual(0, result)
        push.assert_not_called()
        fix.assert_not_called()
        self.assertIn('the subtree update cannot be pulled again',
                      reply.call_args[0][2])

    def test_disabled_with_zero(self):
        """Test that fix_retries=0 is handled in do_step (not called)"""
        mock_mr = gitlab.PickmanMr(
            iid=123,
            title='[pickman] Test MR',
            web_url='https://gitlab.com/mr/123',
            source_branch='cherry-test',
            description='Test',
            pipeline_status='failed',
            pipeline_id=100,
        )
        mock_info = control.NextCommitsInfo(
            commits=['fake'], merge_found=True, advance_to='abc123')
        with mock.patch.object(control, 'run_git'):
            with mock.patch.object(gitlab, 'get_merged_pickman_mrs',
                                   return_value=[]):
                with mock.patch.object(gitlab, 'get_open_pickman_mrs',
                                       return_value=[mock_mr]):
                    with mock.patch.object(
                            control, '_prepare_get_commits',
                            return_value=(mock_info, None)):
                        with mock.patch.object(
                                control,
                                'process_pipeline_failures') as mock_ppf:
                            args = argparse.Namespace(
                                cmd='step', source='us/next',
                                remote='ci', target='master',
                                max_mrs=1, fix_retries=0)
                            with terminal.capture():
                                control.do_step(args, None)

        mock_ppf.assert_not_called()


class TestFailedJobSelection(PipelineFailures):
    """Tests for which failed jobs pickman tries to fix"""

    def test_shared_failures_left_alone(self):
        """Test that failures shared with other MRs get no fix attempt"""
        with terminal.capture():
            dbs = database.Database(self.db_path)
            dbs.start()

            mrs = [self._make_mr()]
            with mock.patch.object(control, 'run_git'), \
                 mock.patch.object(gitlab, 'get_failed_jobs',
                                   return_value=self._failed('samus',
                                                             'snow')), \
                 mock.patch.object(gitlab, 'get_shared_failures',
                                   return_value={'samus': [10, 11],
                                                 'snow': [11, 12]}), \
                 mock.patch.object(agent, 'fix_pipeline') as mock_fix, \
                 mock.patch.object(gitlab, 'push_branch') as mock_push, \
                 mock.patch.object(gitlab, 'reply_to_mr',
                                   return_value=True) as mock_reply:
                result = control.process_pipeline_failures(
                    'ci', mrs, dbs, 'master', 3)

            self.assertEqual(result, 0)
            mock_fix.assert_not_called()
            mock_push.assert_not_called()
            reply_msg = mock_reply.call_args[0][2]
            self.assertIn('lab or infrastructure problem', reply_msg)
            self.assertIn('- samus (!10, !11)', reply_msg)
            self.assertIn('- snow (!11, !12)', reply_msg)

            # Recorded, so not looked at again, but not an attempt
            self.assertTrue(dbs.pfix_has(1, 100))
            self.assertEqual(dbs.pfix_count(1), 0)
            dbs.close()

    def test_shared_failures_left_out(self):
        """Test that only this MR's own failures go to the agent"""
        with terminal.capture():
            dbs = database.Database(self.db_path)
            dbs.start()

            mrs = [self._make_mr()]
            with mock.patch.object(control, 'run_git'), \
                 mock.patch.object(gitlab, 'get_failed_jobs',
                                   return_value=self._failed('samus',
                                                             'sandbox')), \
                 mock.patch.object(gitlab, 'get_shared_failures',
                                   return_value={'samus': [10, 11]}), \
                 mock.patch.object(agent, 'fix_pipeline',
                                   return_value=(False, 'No luck')) \
                    as mock_fix, \
                 mock.patch.object(gitlab, 'reply_to_mr',
                                   return_value=True) as mock_reply, \
                 mock.patch.object(control, '_abort_in_progress') as abort:
                result = control.process_pipeline_failures(
                    'ci', mrs, dbs, 'master', 3)

            self.assertEqual(result, 1)

            # Anything the agent leaves unfinished is abandoned, once after
            # the failure and once before returning to the original branch
            self.assertEqual(2, abort.call_count)
            jobs = mock_fix.call_args[0][2]
            self.assertEqual(['sandbox'], [job.name for job in jobs])
            reply_msg = mock_reply.call_args[0][2]
            self.assertIn('No luck', reply_msg)
            self.assertIn('also fail in other merge requests:\n'
                          '- samus (!10, !11)', reply_msg)
            dbs.close()

    def test_shared_failures_not_rebased(self):
        """Test that failures shared with other MRs do not cause a rebase"""
        with terminal.capture():
            dbs = database.Database(self.db_path)
            dbs.start()

            mrs = [self._make_mr(needs_rebase=True)]
            with mock.patch.object(control, 'run_git') as git, \
                 mock.patch.object(gitlab, 'get_shared_failures',
                                   return_value={'build': [10, 11]}), \
                 mock.patch.object(gitlab, 'push_branch') as push, \
                 mock.patch.object(gitlab, 'reply_to_mr') as reply:
                result = control.process_pipeline_failures(
                    'ci', mrs, dbs, 'master', 3)

            self.assertEqual(result, 0)
            push.assert_not_called()
            self.assertNotIn(mock.call(['rebase', 'ci/master']),
                             git.call_args_list)
            self.assertIn('lab or infrastructure problem',
                          reply.call_args[0][2])
            self.assertTrue(dbs.pfix_has(1, 100))
            dbs.close()

    def test_no_failed_jobs(self):
        """Test a failed pipeline whose failed jobs cannot be found"""
        with terminal.capture():
            dbs = database.Database(self.db_path)
            dbs.start()

            mrs = [self._make_mr(needs_rebase=True)]
            with mock.patch.object(control, 'run_git'), \
                 mock.patch.object(gitlab, 'get_failed_jobs',
                                   return_value=None), \
                 mock.patch.object(gitlab, 'push_branch') as push, \
                 mock.patch.object(agent, 'fix_pipeline') as fix:
                result = control.process_pipeline_failures(
                    'ci', mrs, dbs, 'master', 3)

            self.assertEqual(result, 0)
            push.assert_not_called()
            fix.assert_not_called()
            self.assertTrue(dbs.pfix_has(1, 100))
            dbs.close()
    def _lab_job(self, name='samus', job_id=7, log_tail=None):
        """Build a FailedJob for a board which test/py gives up on"""
        return gitlab.FailedJob(
            id=job_id, name=name, stage='sjg-lab',
            web_url=f'https://gitlab.com/job/{job_id}',
            log_tail=log_tail or LAB_LOG)

    def test_lab_failures_reported(self):
        """Test that lab failures are reported, not rebased or fixed"""
        with terminal.capture():
            dbs = database.Database(self.db_path)
            dbs.start()

            mrs = [self._make_mr(needs_rebase=True)]
            with mock.patch.object(control, 'run_git') as git, \
                 mock.patch.object(gitlab, 'get_failed_jobs',
                                   return_value=[self._lab_job()]), \
                 mock.patch.object(gitlab, 'push_branch') as push, \
                 mock.patch.object(agent, 'fix_pipeline') as fix, \
                 mock.patch.object(gitlab, 'reply_to_mr') as reply:
                result = control.process_pipeline_failures(
                    'ci', mrs, dbs, 'master', 3)

            self.assertEqual(result, 0)
            push.assert_not_called()
            fix.assert_not_called()
            self.assertNotIn(mock.call(['rebase', 'ci/master']),
                             git.call_args_list)
            msg = reply.call_args[0][2]
            self.assertIn('Pipeline 100: no failed job looks to be caused by '
                          'this series', msg)
            self.assertIn(
                '- [samus](https://gitlab.com/job/7): Lab failure: Marking '
                'connection bad - no other tests will run\n'
                '  - pexpect.exceptions.TIMEOUT: Timeout of 25 seconds '
                'exceeded during waiting for login', msg)

            # Recorded, so reported only once, but not an attempt
            self.assertTrue(dbs.pfix_has(1, 100))
            self.assertEqual(0, dbs.pfix_count(1))
            dbs.close()

    def test_place_failure_reported(self):
        """Test that a board held by someone else is not fixed"""
        with terminal.capture():
            dbs = database.Database(self.db_path)
            dbs.start()

            job = self._lab_job('samus_tpl', 785073, PLACE_LOG)
            with mock.patch.object(control, 'run_git'), \
                 mock.patch.object(gitlab, 'get_failed_jobs',
                                   return_value=[job]), \
                 mock.patch.object(agent, 'fix_pipeline') as fix, \
                 mock.patch.object(gitlab, 'reply_to_mr') as reply:
                result = control.process_pipeline_failures(
                    'ci', [self._make_mr()], dbs, 'master', 3)

            self.assertEqual(result, 0)
            fix.assert_not_called()
            msg = reply.call_args[0][2]
            self.assertIn('test/py gave up on the lab board or could not get '
                          'it', msg)
            self.assertIn(
                '- [samus_tpl](https://gitlab.com/job/785073): '
                'labgrid-client: Error: place samus is not acquired by your '
                'user', msg)
            self.assertIn("  - INTERNALERROR> ValueError: Error 1 running "
                          "['u-boot-test-getrole'", msg)
            self.assertEqual(0, dbs.pfix_count(1))
            dbs.close()

    def test_code_failure_fixed(self):
        """Test that a broken build in a lab job is sent for a fix"""
        with terminal.capture():
            dbs = database.Database(self.db_path)
            dbs.start()

            job = self._lab_job('coral', 789508,
                                CODE_LINES['build'] + LAB_LOG)
            with mock.patch.object(control, 'run_git'), \
                 mock.patch.object(gitlab, 'get_failed_jobs',
                                   return_value=[job]), \
                 mock.patch.object(gitlab, 'get_shared_failures',
                                   return_value={}), \
                 mock.patch.object(agent, 'fix_pipeline',
                                   return_value=(False, 'No luck')) as fix, \
                 mock.patch.object(gitlab, 'reply_to_mr') as reply, \
                 mock.patch.object(control, '_abort_in_progress'):
                control.process_pipeline_failures(
                    'ci', [self._make_mr()], dbs, 'master', 3)

            jobs = fix.call_args[0][2]
            self.assertEqual(['coral'], [job.name for job in jobs])
            self.assertNotIn('test/py gave up', reply.call_args[0][2])
            self.assertEqual(1, dbs.pfix_count(1))
            dbs.close()

    def test_qemu_timeout_fixed(self):
        """Test that a QEMU job where test/py gives up is sent for a fix"""
        with terminal.capture():
            dbs = database.Database(self.db_path)
            dbs.start()

            job = gitlab.FailedJob(
                id=812874, name='xilinx_mbv32_smode test.py',
                stage='test.py', web_url='https://gitlab.com/job/812874',
                log_tail=QEMU_LOG)
            with mock.patch.object(control, 'run_git'), \
                 mock.patch.object(gitlab, 'get_failed_jobs',
                                   return_value=[job]), \
                 mock.patch.object(gitlab, 'get_shared_failures',
                                   return_value={}), \
                 mock.patch.object(agent, 'fix_pipeline',
                                   return_value=(False, 'No luck')) as fix, \
                 mock.patch.object(gitlab, 'reply_to_mr') as reply, \
                 mock.patch.object(control, '_abort_in_progress'):
                control.process_pipeline_failures(
                    'ci', [self._make_mr()], dbs, 'master', 3)

            jobs = fix.call_args[0][2]
            self.assertEqual(['xilinx_mbv32_smode test.py'],
                             [job.name for job in jobs])
            self.assertNotIn('test/py gave up', reply.call_args[0][2])
            self.assertEqual(1, dbs.pfix_count(1))
            dbs.close()

    def test_lab_failures_left_out(self):
        """Test that lab failures are left out of a fix attempt"""
        with terminal.capture():
            dbs = database.Database(self.db_path)
            dbs.start()

            mrs = [self._make_mr()]
            with mock.patch.object(control, 'run_git'), \
                 mock.patch.object(
                     gitlab, 'get_failed_jobs',
                     return_value=[self._lab_job()] +
                     self._failed('sandbox')), \
                 mock.patch.object(gitlab, 'get_shared_failures',
                                   return_value={}) as shared, \
                 mock.patch.object(agent, 'fix_pipeline',
                                   return_value=(False, 'No luck')) as fix, \
                 mock.patch.object(gitlab, 'reply_to_mr') as reply, \
                 mock.patch.object(control, '_abort_in_progress'):
                result = control.process_pipeline_failures(
                    'ci', mrs, dbs, 'master', 3)

            self.assertEqual(result, 1)
            shared.assert_called_once_with('ci', 1, ['sandbox'])
            jobs = fix.call_args[0][2]
            self.assertEqual(['sandbox'], [job.name for job in jobs])
            msg = reply.call_args[0][2]
            self.assertIn('No luck', msg)
            self.assertIn('test/py gave up on the lab board', msg)
            self.assertIn('- [samus](https://gitlab.com/job/7): Lab failure',
                          msg)
            self.assertEqual(1, dbs.pfix_count(1))
            dbs.close()


# The end of the log of a job where test/py gives up on the board
LAB_LOG = '''2026-11-08T15:38:08.652294Z 01O No U-Boot prompt; resetting
2026-11-08T15:38:09.136092Z 01O pexpect.exceptions.TIMEOUT: Timeout of 25 \
seconds exceeded during waiting for login
2026-11-08T15:38:09.136097Z 01O Lab failure: Marking connection bad - no \
other tests will run
2026-11-08T15:38:09.136100Z 01O
2026-11-08T15:38:09.136172Z 01O ! _pytest.outcomes.Exit: Lab failure: \
Marking connection bad - no other tests will run !
2026-11-08T15:38:09.200000Z 01O \x1b[32;1m$ u-boot-test-release\x1b[0;m
'''

# The end of the log of a QEMU job where U-Boot does not reach its prompt,
# from job 812874 in pipeline 12243, where test/py gives up just as for a lab
# board
QEMU_LOG = '''2026-11-20T20:26:10.408709Z 01O collected 882 items / 2 \
deselected / 880 selected
2026-11-20T20:26:10.408710Z 01O
2026-11-20T20:26:10.408710Z 01O test/py/tests/test_000_version.py
2026-11-20T20:26:41.415455Z 01O
2026-11-20T20:26:41.415458Z 01O ----------- generated xml file: \
/tmp/xilinx_mbv32_smode/results.xml ------------
2026-11-20T20:26:41.415460Z 01O ! _pytest.outcomes.Exit: Lab timeout: \
Marking connection bad - no other tests will run !
2026-11-20T20:26:41.415462Z 01O ============================ 2 deselected \
in 33.01s ============================
2026-11-20T20:26:41.441460Z 01O +u-boot-test-release xilinx_mbv32_smode qemu
2026-11-20T20:26:51.859034Z 00O section_end:1795206411:step_script
'''

# Part of the log of a job whose board's place someone else holds, from job
# 785073, where test/py stops before it reaches the console
PLACE_LOG = """2026-11-16T13:15:08.669185Z 01E INTERNALERROR> ValueError: \
Error 1 running ['u-boot-test-getrole', 'samus_tpl', '--configure']:
2026-11-16T13:15:08.669185Z 01E INTERNALERROR> labgrid-client: Error: place \
samus is not acquired by your user, acquired by labgrid. To work \
simultaneously, labgrid can execute labgrid-client -p samus allow \
ellesmere/gitlab-runner
2026-11-16T13:15:08.778231Z 01O \x1b[32;1m$ U_BOOT_BOARD_IDENTITY="${ROLE}" \
u-boot-test-release || true\x1b[0;m
2026-11-16T13:15:09.219115Z 01E labgrid-client: Error: place samus is \
acquired by a different user (kea/labgrid), use --kick if you are sure
"""

# Lines which show that the code under test, not the lab, makes test/py give
# up on the board, from jobs in pipeline 11878
CODE_LINES = {
    'build': """2026-11-16T21:20:42.572350Z 01O     raise \
ValueError(f'build failed: {fail}')
2026-11-16T21:20:42.572351Z 01O ValueError: build failed: \x1b[1;31m+\
\x1b[1;33mImage 'rom' has faked external blobs and is non-functional: \
descriptor.bin fsp_m.bin fsp_s.bin vbt.bin\x1b[0m\r
""",
    'make': """2026-11-16T21:22:48.599535Z 01O \x1b[1;31m+make[2]: *** \
[dts/Makefile:60: arch-dtbs] Error 2\x1b[0m\r
2026-11-16T21:22:48.599536Z 01O \x1b[1;31m+make: *** [Makefile:185: \
sub-make] Error 2\x1b[0m\r
""",
    'no-binary': """2026-11-16T21:21:49.535015Z 01O FileNotFoundError: \
Local file /home/sglass/dev/gitlab-runner/builds/8/1/u-boot not found
""",
    'boot': """2026-11-16T21:23:43.822978Z 01O initcall_run_r(): event \
12/(unknown) failed
2026-11-16T21:23:43.822978Z 01O ### ERROR ### Please RESET the board ###
""",
}

# A full disk in the lab, from job 786756, which is still a lab failure
DISK_FULL_LOG = """2026-11-16T16:53:40.432203Z 01O OSError: [Errno 28] No \
space left on device
2026-11-16T16:53:40.432204Z 01O During handling of the above exception, \
another exception occurred:
"""

class TestLabFailure(unittest.TestCase):
    """Tests for lab_failure()"""

    def test_found(self):
        """Test finding the reason and the error behind it"""
        self.assertEqual(
            ('Lab failure: Marking connection bad - no other tests will run',
             'pexpect.exceptions.TIMEOUT: Timeout of 25 seconds exceeded '
             'during waiting for login'),
            control.lab_failure(LAB_LOG))

    def test_timeout(self):
        """Test a lab timeout, with nothing before it"""
        self.assertEqual(
            ("Lab timeout: Timeout executing 'ut dm'", ''),
            control.lab_failure("E   Lab timeout: Timeout executing 'ut dm'"))

    def test_place(self):
        """Test a board whose place someone else holds"""
        self.assertEqual(
            ('labgrid-client: Error: place samus is not acquired by your '
             'user, acquired by labgrid. To work simultaneously, labgrid can '
             'execute labgrid-client -p samus allow ellesmere/gitlab-runner',
             "INTERNALERROR> ValueError: Error 1 running "
             "['u-boot-test-getrole', 'samus_tpl', '--configure']:"),
            control.lab_failure(PLACE_LOG))

        # Without labgrid's prefix, the whole line is the reason
        line = 'place xu3 is not acquired on this computer'
        self.assertEqual((line, ''), control.lab_failure(line))

    def test_not_lab(self):
        """Test a job which fails for some other reason"""
        self.assertIsNone(control.lab_failure('FAILED test_ut.py - assert'))
        self.assertIsNone(control.lab_failure(''))
        self.assertIsNone(control.lab_failure(None))

    def test_code(self):
        """Test a job where the code under test makes test/py give up"""
        for name, line in CODE_LINES.items():
            with self.subTest(name):
                self.assertIsNone(control.lab_failure(line + LAB_LOG))

    def test_code_disk_full(self):
        """Test that a full disk in the lab is still a lab failure"""
        log = CODE_LINES['make'] + DISK_FULL_LOG + LAB_LOG
        reason, _ = control.lab_failure(log)
        self.assertEqual(
            'Lab failure: Marking connection bad - no other tests will run',
            reason)

class TestStepFixRetries(unittest.TestCase):
    """Tests for --fix-retries argument parsing."""

    def test_default(self):
        """Test default fix-retries value for step"""
        args = pickman.parse_args(['step', 'us/next'])
        self.assertEqual(args.fix_retries, 3)

    def test_custom(self):
        """Test custom fix-retries value for step"""
        args = pickman.parse_args(['step', 'us/next', '--fix-retries', '5'])
        self.assertEqual(args.fix_retries, 5)

    def test_zero_disables(self):
        """Test that fix-retries=0 is accepted"""
        args = pickman.parse_args(['step', 'us/next', '--fix-retries', '0'])
        self.assertEqual(args.fix_retries, 0)

    def test_poll_default(self):
        """Test default fix-retries value for poll"""
        args = pickman.parse_args(['poll', 'us/next'])
        self.assertEqual(args.fix_retries, 3)

    def test_poll_custom(self):
        """Test custom fix-retries value for poll"""
        args = pickman.parse_args(['poll', 'us/next', '--fix-retries', '1'])
        self.assertEqual(args.fix_retries, 1)


class TestIsMergeInProgress(unittest.TestCase):
    """Tests for _is_merge_in_progress helper."""

    def test_merge_in_progress(self):
        """Test returns True when MERGE_HEAD exists."""
        with mock.patch.object(control, 'run_git', return_value='abc123'):
            self.assertTrue(control._is_merge_in_progress())

    def test_no_merge_in_progress(self):
        """Test returns False when MERGE_HEAD does not exist."""
        with mock.patch.object(control, 'run_git',
                               side_effect=Exception('not found')):
            self.assertFalse(control._is_merge_in_progress())


class TestSubtreeRunUpdateReturnValues(unittest.TestCase):
    """Tests for _subtree_run_update return values."""

    def test_returns_ok_on_success(self):
        """Test returns SUBTREE_OK on successful update."""
        mock_result = command.CommandResult('done', '', '', 0)
        with terminal.capture():
            with mock.patch.object(control.command, 'run_one',
                                   return_value=mock_result):
                ret = control._subtree_run_update('dts', 'v6.15-dts')
        self.assertEqual(ret, control.SUBTREE_OK)

    def test_returns_conflict_when_merge_in_progress(self):
        """Test returns SUBTREE_CONFLICT when merge state exists."""
        mock_result = command.CommandResult(
            '', 'CONFLICT', '', 1)
        with terminal.capture():
            with mock.patch.object(control.command, 'run_one',
                                   return_value=mock_result):
                with mock.patch.object(control, '_is_merge_in_progress',
                                       return_value=True):
                    ret = control._subtree_run_update('dts', 'v6.15-dts')
        self.assertEqual(ret, control.SUBTREE_CONFLICT)

    def test_returns_fail_when_no_merge(self):
        """Test returns SUBTREE_FAIL when script fails without merge."""
        mock_result = command.CommandResult(
            '', 'error', '', 1)
        with terminal.capture():
            with mock.patch.object(control.command, 'run_one',
                                   return_value=mock_result):
                with mock.patch.object(control, '_is_merge_in_progress',
                                       return_value=False):
                    with mock.patch.object(control, 'run_git'):
                        ret = control._subtree_run_update(
                            'dts', 'v6.15-dts')
        self.assertEqual(ret, control.SUBTREE_FAIL)

    def test_returns_fail_on_exception(self):
        """Test returns SUBTREE_FAIL when script raises exception."""
        with terminal.capture():
            with mock.patch.object(control.command, 'run_one',
                                   side_effect=Exception('boom')):
                ret = control._subtree_run_update('dts', 'v6.15-dts')
        self.assertEqual(ret, control.SUBTREE_FAIL)


class TestSubtreeConflictPrompt(unittest.TestCase):
    """Tests for build_subtree_conflict_prompt."""

    def test_dts_prompt_content(self):
        """Test prompt contains correct details for dts subtree."""
        prompt = agent.build_subtree_conflict_prompt(
            'dts', 'v6.15-dts', 'dts/upstream')
        self.assertIn('dts/upstream', prompt)
        self.assertIn('v6.15-dts', prompt)
        self.assertIn('MERGE_HEAD', prompt)
        self.assertIn('git commit --no-edit', prompt)
        self.assertIn('git merge --abort', prompt)

    def test_mbedtls_prompt_content(self):
        """Test prompt contains correct details for mbedtls subtree."""
        prompt = agent.build_subtree_conflict_prompt(
            'mbedtls', 'v3.6.0', 'lib/mbedtls/external/mbedtls')
        self.assertIn('lib/mbedtls/external/mbedtls', prompt)
        self.assertIn('v3.6.0', prompt)
        self.assertIn("'mbedtls'", prompt)


class TestResolveSubtreeConflicts(unittest.TestCase):
    """Tests for resolve_subtree_conflicts."""

    def test_success(self):
        """Test successful conflict resolution."""
        mock_collect = mock.AsyncMock(return_value=(True, 'resolved'))
        with terminal.capture():
            with mock.patch('u_boot_pylib.claude.AGENT_AVAILABLE', True), \
                 mock.patch.object(agent, 'run_agent_collect',
                                   mock_collect), \
                 mock.patch.object(agent, 'ClaudeAgentOptions',
                                   create=True):
                success, log = agent.resolve_subtree_conflicts(
                    'dts', 'v6.15-dts', 'dts/upstream',
                    '/tmp/test')
        self.assertTrue(success)
        self.assertEqual(log, 'resolved')

    def test_failure(self):
        """Test failed conflict resolution."""
        mock_collect = mock.AsyncMock(return_value=(False, 'failed'))
        with terminal.capture():
            with mock.patch('u_boot_pylib.claude.AGENT_AVAILABLE', True), \
                 mock.patch.object(agent, 'run_agent_collect',
                                   mock_collect), \
                 mock.patch.object(agent, 'ClaudeAgentOptions',
                                   create=True):
                success, log = agent.resolve_subtree_conflicts(
                    'dts', 'v6.15-dts', 'dts/upstream',
                    '/tmp/test')
        self.assertFalse(success)

    def test_sdk_unavailable(self):
        """Test returns failure when SDK is not available."""
        with terminal.capture():
            with mock.patch('u_boot_pylib.claude.AGENT_AVAILABLE', False):
                success, log = agent.resolve_subtree_conflicts(
                    'dts', 'v6.15-dts', 'dts/upstream', '/tmp/test')
        self.assertFalse(success)
        self.assertEqual(log, '')


# A diff covering the cases which matter: a change, a file with two hunks, a
# file deleted downstream and a binary file
#
# The lines are joined rather than written as one string, since a diff has
# leading spaces and tabs which are not welcome in a source file
DRIFT_DIFF = '\n'.join([
    'diff --git a/README b/README',
    'index 5653f68..f43d956 100644',
    '--- a/README',
    '+++ b/README',
    '@@ -1,4 +1,4 @@',
    '- # SPDX-License-Identifier: GPL-2.0+',
    '+# SPDX-License-Identifier: GPL-2.0+',
    ' #',
    ' # (C) Copyright 2000',
    ' #',
    'diff --git a/drivers/video/vid.c b/drivers/video/vid.c',
    'index 1111111..2222222 100644',
    '--- a/drivers/video/vid.c',
    '+++ b/drivers/video/vid.c',
    '@@ -10,6 +10,7 @@ static int probe(void)',
    ' {',
    ' \tint ret;',
    ' ',
    '+\tdebug("hello\\n");',
    ' \tret = init();',
    ' \tif (ret)',
    ' \t\treturn ret;',
    '@@ -30,3 +31,4 @@ int remove(void)',
    ' \tfree(priv);',
    ' \treturn 0;',
    ' }',
    '+/* end */',
    'diff --git a/tools/old.c b/tools/old.c',
    'deleted file mode 100644',
    'index 3333333..0000000',
    '--- a/tools/old.c',
    '+++ /dev/null',
    '@@ -1,3 +0,0 @@',
    '-int main(void)',
    '-{',
    '-}',
    'diff --git a/logo.bmp b/logo.bmp',
    'index 4444444..5555555 100644',
    'Binary files a/logo.bmp and b/logo.bmp differ',
    '',
])


class TestDriftFingerprint(unittest.TestCase):
    """Tests for hunk fingerprinting"""

    def test_ignores_context(self):
        """Test that only added and removed lines affect the fingerprint"""
        first = drift.fingerprint(['@@ -1,2 +1,2 @@', '-old', '+new', ' ctx'])
        second = drift.fingerprint(
            ['@@ -99,2 +99,2 @@ func()', '-old', '+new', ' different ctx'])
        self.assertEqual(first, second)

    def test_content_change(self):
        """Test that a change to the delta changes the fingerprint"""
        first = drift.fingerprint(['@@ -1,2 +1,2 @@', '-old', '+new'])
        second = drift.fingerprint(['@@ -1,2 +1,2 @@', '-old', '+other'])
        self.assertNotEqual(first, second)

    def test_length(self):
        """Test that a fingerprint is the expected length"""
        fprint = drift.fingerprint(['@@ -1 +1 @@', '+x'])
        self.assertEqual(len(fprint), drift.FP_LEN)

    def test_non_utf8(self):
        """Test that a line which is not valid UTF-8 can be fingerprinted"""
        raw = b'+caf\xf3'.decode('utf-8', errors='surrogateescape')
        fprint = drift.fingerprint(['@@ -1 +1 @@', raw])
        self.assertEqual(len(fprint), drift.FP_LEN)


class TestDriftAddedLines(unittest.TestCase):
    """Tests for working out which downstream lines a hunk adds"""

    def test_added(self):
        """Test that added lines get the correct downstream line numbers"""
        lines = ['@@ -10,3 +10,4 @@', ' ctx', '+one', ' ctx', '+two']
        self.assertEqual(drift.added_lines(10, lines), [11, 13])

    def test_removed_takes_no_space(self):
        """Test that a removed line does not advance the line number"""
        lines = ['@@ -10,3 +10,2 @@', ' ctx', '-gone', '+new']
        self.assertEqual(drift.added_lines(10, lines), [11])

    def test_no_newline_marker(self):
        """Test that the 'no newline at end of file' note is not a line"""
        lines = ['@@ -1,1 +1,1 @@', '-old', '\\ No newline at end of file',
                 '+new']
        self.assertEqual(drift.added_lines(1, lines), [1])

    def test_deletion_only(self):
        """Test that a hunk which only removes lines adds nothing"""
        lines = ['@@ -1,3 +0,0 @@', '-one', '-two', '-three']
        self.assertEqual(drift.added_lines(0, lines), [])


class TestDriftParseDiff(unittest.TestCase):
    """Tests for parsing git diff output"""

    def setUp(self):
        """Set up test fixtures"""
        self.fdiffs = drift.parse_diff(DRIFT_DIFF)
        self.by_path = {fdiff.path: fdiff for fdiff in self.fdiffs}

    def test_empty(self):
        """Test that an empty diff produces nothing"""
        self.assertEqual(drift.parse_diff(''), [])

    def test_files_found(self):
        """Test that every file in the diff is found"""
        self.assertEqual(
            [fdiff.path for fdiff in self.fdiffs],
            ['README', 'drivers/video/vid.c', 'tools/old.c', 'logo.bmp'])

    def test_hunks(self):
        """Test that a file with two hunks yields both"""
        fdiff = self.by_path['drivers/video/vid.c']
        self.assertEqual(len(fdiff.hunks), 2)
        self.assertEqual(fdiff.hunks[0].start, 10)
        self.assertEqual(fdiff.hunks[0].count, 7)
        self.assertEqual(fdiff.hunks[0].added, [13])
        self.assertEqual(fdiff.hunks[1].added, [34])

    def test_hunk_without_count(self):
        """Test a hunk header which gives no line count, meaning one line"""
        diff = ('diff --git a/f b/f\n--- a/f\n+++ b/f\n'
                '@@ -1 +1 @@\n-old\n+new\n')
        hunk = drift.parse_diff(diff)[0].hunks[0]
        self.assertEqual(hunk.start, 1)
        self.assertEqual(hunk.count, 1)

    def test_header_kept(self):
        """Test that the header is kept, so a patch can be rebuilt"""
        fdiff = self.by_path['README']
        self.assertEqual(fdiff.header[0], 'diff --git a/README b/README')
        self.assertIn('--- a/README', fdiff.header)
        self.assertIn('+++ b/README', fdiff.header)

    def test_binary(self):
        """Test that a binary difference is flagged and has no hunks"""
        fdiff = self.by_path['logo.bmp']
        self.assertTrue(fdiff.binary)
        self.assertEqual(fdiff.hunks, [])

    def test_deleted(self):
        """Test that a file deleted downstream is flagged"""
        self.assertTrue(self.by_path['tools/old.c'].deleted)
        self.assertFalse(self.by_path['README'].deleted)

    def test_preamble_ignored(self):
        """Test that anything before the first file is ignored"""
        fdiffs = drift.parse_diff('some noise\n' + DRIFT_DIFF)
        self.assertEqual(len(fdiffs), 4)


class TestDriftAccepts(unittest.TestCase):
    """Tests for the accept file"""

    def test_read(self):
        """Test reading entries, skipping comments and blank lines"""
        text = ('# a comment\n'
                '\n'
                'README                 *        Our fix for line 1\n'
                'drivers/video/vid.c    a1b2c3d  Needed by bootstd\n')
        accepts = drift.read_accepts(text)
        self.assertEqual(len(accepts), 2)
        self.assertEqual(accepts[0],
                         drift.Accept('README', '*', 'Our fix for line 1'))
        self.assertEqual(accepts[1].fingerprint, 'a1b2c3d')
        self.assertEqual(accepts[1].reason, 'Needed by bootstd')

    def test_read_empty(self):
        """Test that an empty accept file yields no entries"""
        self.assertEqual(drift.read_accepts(''), [])

    def test_read_malformed(self):
        """Test that a line with too few fields is reported"""
        with self.assertRaises(ValueError) as exc:
            drift.read_accepts('README *\n')
        self.assertIn('README *', str(exc.exception))
        self.assertIn(':1:', str(exc.exception))

    def test_round_trip(self):
        """Test that entries survive being written and read back"""
        accepts = [drift.Accept('README', '*', 'Our fix'),
                   drift.Accept('a/b.c', 'abc123def456', 'Downstream tweak')]
        again = drift.read_accepts(drift.format_accepts(accepts))
        self.assertEqual(sorted(accepts), again)

    def test_format_sorted(self):
        """Test that entries are sorted, to keep the diff small"""
        accepts = [drift.Accept('zzz', '*', 'Last'),
                   drift.Accept('aaa', '*', 'First')]
        out = drift.format_accepts(accepts)
        self.assertLess(out.index('First'), out.index('Last'))

    def test_format_header(self):
        """Test that the file explains itself"""
        out = drift.format_accepts([])
        self.assertIn('deltas from upstream which are intentional', out)
        self.assertTrue(out.endswith('\n'))


class TestDriftMatchAccept(unittest.TestCase):
    """Tests for matching a hunk against the accept file"""

    def test_whole_file(self):
        """Test that '*' covers every hunk in a file"""
        accepts = [drift.Accept('README', '*', 'Our fix')]
        self.assertEqual(
            drift.match_accept(accepts, 'README', 'abc123').reason, 'Our fix')

    def test_one_hunk(self):
        """Test that a fingerprint covers only that hunk"""
        accepts = [drift.Accept('a/b.c', 'abc123', 'Wanted')]
        self.assertIsNotNone(drift.match_accept(accepts, 'a/b.c', 'abc123'))
        self.assertIsNone(drift.match_accept(accepts, 'a/b.c', 'other1'))

    def test_glob(self):
        """Test that a glob covers the files it matches"""
        accepts = [drift.Accept('arch/arm/dts/*.dtsi', '*', 'Ours')]
        self.assertIsNotNone(
            drift.match_accept(accepts, 'arch/arm/dts/k3.dtsi', 'abc123'))
        self.assertIsNone(
            drift.match_accept(accepts, 'arch/arm/dts/k3.dts', 'abc123'))

    def test_directory(self):
        """Test that a pattern ending in '/' covers everything below it"""
        accepts = [drift.Accept('test/hooks/', '*', 'Downstream hooks')]
        self.assertIsNotNone(
            drift.match_accept(accepts, 'test/hooks/deep/f.py', 'abc123'))
        self.assertIsNone(
            drift.match_accept(accepts, 'test/other/f.py', 'abc123'))

    def test_no_match(self):
        """Test that an unrelated file does not match"""
        accepts = [drift.Accept('README', '*', 'Our fix')]
        self.assertIsNone(drift.match_accept(accepts, 'Makefile', 'abc123'))


class TestDriftClassify(unittest.TestCase):
    """Tests for classifying hunks as wanted, accepted or drift"""

    def setUp(self):
        """Set up test fixtures"""
        self.by_path = {fdiff.path: fdiff
                        for fdiff in drift.parse_diff(DRIFT_DIFF)}
        self.vid = self.by_path['drivers/video/vid.c']

    def test_no_downstream_commit(self):
        """Test that every hunk is drift when nothing touched the file"""
        verdicts = drift.classify(self.vid, [], None)
        self.assertEqual([vdt.state for vdt in verdicts],
                         [drift.DRIFT, drift.DRIFT])

    def test_accepted(self):
        """Test that the accept file exempts a hunk"""
        fprint = self.vid.hunks[0].fingerprint
        accepts = [drift.Accept('drivers/video/vid.c', fprint, 'Wanted')]
        verdicts = drift.classify(self.vid, accepts, None)
        self.assertEqual(verdicts[0].state, drift.ACCEPTED)
        self.assertEqual(verdicts[0].reason, 'Wanted')
        self.assertEqual(verdicts[1].state, drift.DRIFT)

    def test_blame_wanted(self):
        """Test that a hunk a downstream commit wrote is wanted"""
        # The first hunk adds line 13, the second adds line 34
        blame = {13: 'abc123'}
        verdicts = drift.classify(self.vid, [], blame)
        self.assertEqual(verdicts[0].state, drift.WANTED)
        self.assertEqual(verdicts[0].reason, 'abc123')
        self.assertEqual(verdicts[1].state, drift.DRIFT)

    def test_blame_no_owner(self):
        """Test that a hunk no downstream commit wrote is drift"""
        verdicts = drift.classify(self.vid, [], {999: 'abc123'})
        self.assertEqual([vdt.state for vdt in verdicts],
                         [drift.DRIFT, drift.DRIFT])

    def test_deletion_kept_when_blamed(self):
        """Test that a deletion is left alone when blame is in use

        Blame can say who wrote a line but not who deleted one, so reverting
        it might resurrect code a downstream commit meant to remove.
        """
        old = self.by_path['tools/old.c']
        verdicts = drift.classify(old, [], {})
        self.assertEqual(verdicts[0].state, drift.WANTED)
        self.assertEqual(verdicts[0].reason, 'deletion')

    def test_absent_file(self):
        """Test that a file upstream has and we lack is absent, not drift

        Nothing was mangled here: the change never arrived, so putting it
        back adds a whole file rather than tidying one.
        """
        old = self.by_path['tools/old.c']
        verdicts = drift.classify(old, [], None)
        self.assertEqual(verdicts[0].state, drift.ABSENT)


# A defconfig where one line has moved, all within a single hunk
REORDER_DIFF = '\n'.join([
    'diff --git a/configs/a_defconfig b/configs/a_defconfig',
    '--- a/configs/a_defconfig',
    '+++ b/configs/a_defconfig',
    '@@ -1,4 +1,4 @@',
    ' CONFIG_ARM=y',
    '-CONFIG_DRAM_CLK=480',
    ' CONFIG_SPL=y',
    '+CONFIG_DRAM_CLK=480',
    '',
])

# The same move, but far enough that it lands in two separate hunks
REORDER_SPLIT_DIFF = '\n'.join([
    'diff --git a/configs/b_defconfig b/configs/b_defconfig',
    '--- a/configs/b_defconfig',
    '+++ b/configs/b_defconfig',
    '@@ -1,3 +1,2 @@',
    ' CONFIG_ARM=y',
    '-CONFIG_DRAM_CLK=480',
    ' CONFIG_SPL=y',
    '@@ -40,2 +39,3 @@',
    ' CONFIG_NET=y',
    '+CONFIG_DRAM_CLK=480',
    ' CONFIG_USB=y',
    '',
])


class TestDriftVersion(unittest.TestCase):
    """Tests for leaving this tree's version numbers alone"""

    MAKEFILE = ('# SPDX-License-Identifier: GPL-2.0+\n\nVERSION = 2026\n'
                'PATCHLEVEL = 02\nSUBLEVEL =\nEXTRAVERSION = -rc1\n'
                'NAME =\n')

    @staticmethod
    def _hunk(body, path='Makefile'):
        """Parse a hunk of a diff of one file"""
        diff = (f'diff --git a/{path} b/{path}\n--- a/{path}\n+++ b/{path}\n'
                + body)
        return drift.parse_diff(diff)[0]

    def test_lines(self):
        """Test finding and putting back the version lines"""
        want = drift.version_lines(self.MAKEFILE)
        self.assertEqual({'VERSION': 'VERSION = 2026',
                          'PATCHLEVEL': 'PATCHLEVEL = 02',
                          'SUBLEVEL': 'SUBLEVEL =',
                          'EXTRAVERSION': 'EXTRAVERSION = -rc1'}, want)
        theirs = self.MAKEFILE.replace('02', '10').replace('-rc1', '-rc5')
        theirs += 'VERSION = later\n'
        self.assertEqual(self.MAKEFILE + 'VERSION = later\n',
                         drift.keep_version(theirs, want))

    def test_only_version(self):
        """Test that a hunk which only changes the version is accepted"""
        fdiff = self._hunk('@@ -3,4 +3,4 @@\n VERSION = 2026\n'
                           '-PATCHLEVEL = 10\n+PATCHLEVEL = 02\n SUBLEVEL =\n'
                           '-EXTRAVERSION = -rc4\n+EXTRAVERSION = -rc1\n')
        self.assertIsNone(drift.strip_version(fdiff.hunks[0]))
        vdt = drift.classify(fdiff, [])[0]
        self.assertEqual((drift.ACCEPTED, drift.VERSION_REASON),
                         (vdt.state, vdt.reason))

    def test_mixed(self):
        """Test a hunk which changes the version along with other lines

        Reverting what is left must keep the version lines.
        """
        fdiff = self._hunk('@@ -5,3 +5,3 @@\n SUBLEVEL =\n'
                           '-EXTRAVERSION = -rc4\n+EXTRAVERSION = -rc1\n'
                           '-NAME = up\n+NAME =\n')
        hunk = drift.strip_version(fdiff.hunks[0])
        self.assertEqual(['@@ -5,3 +5,3 @@', ' SUBLEVEL =',
                          ' EXTRAVERSION = -rc1', '-NAME = up', '+NAME ='],
                         hunk.lines)
        self.assertEqual([7], hunk.added)
        self.assertEqual(drift.fingerprint(hunk.lines), hunk.fingerprint)
        vdt = drift.classify(fdiff, [])[0]
        self.assertEqual((drift.DRIFT, hunk), (vdt.state, vdt.hunk))

        # The patch reverts NAME and leaves the version alone
        test_dir = tempfile.mkdtemp()
        self.addCleanup(shutil.rmtree, test_dir)
        _git_init(test_dir)
        tools.write_file(os.path.join(test_dir, 'Makefile'), self.MAKEFILE,
                         binary=False)
        patch = drift.build_patch([fdiff], {'Makefile': [vdt]})
        subprocess.run(['git', '-C', test_dir, 'apply', '-R'], check=True,
                       input=patch, text=True, capture_output=True)
        self.assertEqual(self.MAKEFILE.replace('NAME =', 'NAME = up'),
                         tools.read_file(os.path.join(test_dir, 'Makefile'),
                                         binary=False))

    def test_other_file(self):
        """Test that the rule covers only the top-level Makefile"""
        fdiff = self._hunk('@@ -1 +1 @@\n-VERSION = 1\n+VERSION = 2\n',
                           'lib/Makefile')
        self.assertIs(fdiff.hunks[0], drift.strip_version(fdiff.hunks[0]))
        fdiff = self._hunk('@@ -7 +7 @@\n-NAME = up\n+NAME =\n')
        self.assertIs(fdiff.hunks[0], drift.strip_version(fdiff.hunks[0]))


class TestDriftReorder(unittest.TestCase):
    """Tests for spotting hunks which only move lines about"""

    def test_hunk_reorder(self):
        """Test that a hunk which moves a line within itself is a reorder"""
        fdiff = drift.parse_diff(REORDER_DIFF)[0]
        self.assertTrue(drift.is_reorder(fdiff.hunks[0]))
        self.assertTrue(drift.is_reorder_file(fdiff))

    def test_file_reorder_across_hunks(self):
        """Test that a line moved between hunks is a reorder of the file

        Neither hunk is a reorder on its own - one only removes, the other
        only adds - but together they say the same as upstream.
        """
        fdiff = drift.parse_diff(REORDER_SPLIT_DIFF)[0]
        self.assertFalse(drift.is_reorder(fdiff.hunks[0]))
        self.assertFalse(drift.is_reorder(fdiff.hunks[1]))
        self.assertTrue(drift.is_reorder_file(fdiff))

    def test_real_change_is_not_reorder(self):
        """Test that a hunk which alters a line is not a reorder"""
        fdiff = drift.parse_diff(DRIFT_DIFF)[0]
        self.assertFalse(drift.is_reorder(fdiff.hunks[0]))
        self.assertFalse(drift.is_reorder_file(fdiff))

    def test_binary_is_not_a_reorder(self):
        """Test that a binary file is never called a reorder

        There are no hunks to compare, so nothing can be said about the
        order of its lines.
        """
        fdiff = drift.FileDiff('logo.bmp', [], [], True, False)
        self.assertFalse(drift.is_reorder_file(fdiff))

    def test_no_hunks_is_not_a_reorder(self):
        """Test that a file with no hunks is not a reorder"""
        fdiff = drift.FileDiff('a.c', [], [], False, False)
        self.assertFalse(drift.is_reorder_file(fdiff))

    def test_classify_reorder(self):
        """Test that a reorder is classified apart from drift"""
        fdiff = drift.parse_diff(REORDER_SPLIT_DIFF)[0]
        verdicts = drift.classify(fdiff, [], None)
        self.assertEqual([vdt.state for vdt in verdicts],
                         [drift.REORDER, drift.REORDER])

    def test_accept_beats_reorder(self):
        """Test that an accepted hunk stays accepted, not a reorder"""
        fdiff = drift.parse_diff(REORDER_DIFF)[0]
        accepts = [drift.Accept('configs/a_defconfig', '*', 'Ours')]
        verdicts = drift.classify(fdiff, accepts, None)
        self.assertEqual(verdicts[0].state, drift.ACCEPTED)

    def test_reorder_is_not_reverted(self):
        """Test that a reorder is left out of the revert patch"""
        fdiff = drift.parse_diff(REORDER_SPLIT_DIFF)[0]
        verdicts = {fdiff.path: drift.classify(fdiff, [], None)}
        self.assertEqual(drift.build_patch([fdiff], verdicts), '')


# Differences which only adapt upstream to a split config, and one which does
# more than that
SPLIT_DIFF = '\n'.join([
    'diff --git a/test/dm/lwip.c b/test/dm/lwip.c',
    '--- a/test/dm/lwip.c',
    '+++ b/test/dm/lwip.c',
    '@@ -1,3 +1,3 @@',
    ' #include <dm.h>',
    '-#if CONFIG_IS_ENABLED(NET_LWIP)',
    '+#if IS_ENABLED(CONFIG_NET_LWIP)',
    ' #endif',
    '@@ -20,3 +20,3 @@',
    ' {',
    '-\treturn CONFIG_VAL(SYS_MALLOC_LEN);',
    '+\treturn CONFIG_SYS_MALLOC_LEN + 1;',
    ' }',
    '@@ -30,1 +30,1 @@',
    '-\tulong a = CONFIG_VAL(TEXT_BASE), b = CONFIG_TEXT_BASE;',
    '+\tulong a = CONFIG_TEXT_BASE, b = CONFIG_PPL_TEXT_BASE;',
    'diff --git a/drivers/Makefile b/drivers/Makefile',
    '--- a/drivers/Makefile',
    '+++ b/drivers/Makefile',
    '@@ -1,2 +1,2 @@',
    '-obj-$(CONFIG_$(PHASE_)FOO) += foo.o',
    '+obj-$(CONFIG_FOO) += foo.o',
    ' obj-y += bar.o',
    'diff --git a/configs/c_defconfig b/configs/c_defconfig',
    '--- a/configs/c_defconfig',
    '+++ b/configs/c_defconfig',
    '@@ -1,3 +1,2 @@',
    ' CONFIG_ARM=y',
    '-CONFIG_TEXT_BASE=0x1000',
    ' CONFIG_SPL=y',
    '@@ -40,2 +39,3 @@',
    ' CONFIG_NET=y',
    '+CONFIG_PPL_TEXT_BASE=0x1000',
    ' CONFIG_USB=y',
    'diff --git a/board/b/Kconfig b/board/b/Kconfig',
    '--- a/board/b/Kconfig',
    '+++ b/board/b/Kconfig',
    '@@ -1,3 +1,3 @@',
    '-config TEXT_BASE',
    '+config PPL_TEXT_BASE',
    ' \tdefault 0x1000',
    '@@ -9,2 +9,2 @@',
    '-\tdefault 0x2000',
    '+\tdefault 0x3000',
    'diff --git a/doc/b.rst b/doc/b.rst',
    '--- a/doc/b.rst',
    '+++ b/doc/b.rst',
    '@@ -1 +1 @@',
    '-Use CONFIG_IS_ENABLED(FOO) here',
    '+Use IS_ENABLED(CONFIG_FOO) here',
    '',
])


class TestDriftSplit(unittest.TestCase):
    """Tests for differences which only adapt upstream to a split config"""

    def setUp(self):
        """Set up test fixtures"""
        self.fdiffs = drift.parse_diff(SPLIT_DIFF)

    def _states(self, renamed):
        """Classify each file, with no blame

        Args:
            renamed (set of str): Old names of renamed options, or None

        Return:
            list of list of str: State of each hunk, for each file
        """
        return [[vdt.state for vdt in drift.classify(fdiff, [], None,
                                                     renamed)]
                for fdiff in self.fdiffs]

    def test_classify_split(self):
        """Test that only a split-config conversion is classified apart"""
        split, dft = drift.SPLIT, drift.DRIFT
        self.assertEqual([[split, dft, split], [split], [split, split],
                          [split, dft], [dft]],
                         self._states({'TEXT_BASE'}))

        # Some need the rename
        self.assertEqual([[split, dft, dft], [split], [dft, dft], [dft, dft],
                          [dft]], self._states(set()))

        # A tree without a split config has none
        self.assertEqual([[dft] * 3, [dft], [dft, dft], [dft, dft], [dft]],
                         self._states(None))

        # A downstream commit which accounts for a hunk still does
        verdicts = drift.classify(self.fdiffs[0], [], {2: 'abc'}, set())
        self.assertEqual([(drift.WANTED, 'abc'), (dft, None), (dft, None)],
                         [(vdt.state, vdt.reason) for vdt in verdicts])
        verdicts = drift.classify(self.fdiffs[0], [], {}, {'TEXT_BASE'})
        self.assertEqual([split, dft, split], [vdt.state for vdt in verdicts])

    def test_is_split(self):
        """Test checking whether hunks only adapt upstream"""
        lwip = self.fdiffs[0]
        self.assertTrue(drift.is_split_conversion(lwip.path, lwip.hunks[:1],
                                                  set()))
        self.assertFalse(drift.is_split_conversion(lwip.path, lwip.hunks,
                                                   set()))

        # A hunk which only adds or only removes lines is not a conversion
        defconfig = self.fdiffs[2]
        for hunks in defconfig.hunks[:1], defconfig.hunks[1:]:
            self.assertFalse(drift.is_split_conversion(defconfig.path, hunks,
                                                       {'TEXT_BASE'}))
        blank = drift.parse_diff('\n'.join([
            'diff --git a/a.c b/a.c', '--- a/a.c', '+++ b/a.c',
            '@@ -1,1 +1,2 @@', ' int a;', '+', '']))[0]
        self.assertFalse(drift.is_split_conversion('a.c', blank.hunks, set()))

        # A savedefconfig may move a renamed option
        moved = drift.parse_diff('\n'.join([
            'diff --git a/configs/d_defconfig b/configs/d_defconfig',
            '--- a/configs/d_defconfig', '+++ b/configs/d_defconfig',
            '@@ -1,2 +1,2 @@', '-CONFIG_TEXT_BASE=0x1000', '-CONFIG_SPL=y',
            '+CONFIG_SPL=y', '+CONFIG_PPL_TEXT_BASE=0x1000', '']))[0]
        self.assertTrue(drift.is_split_conversion(moved.path, moved.hunks,
                                                  {'TEXT_BASE'}))

    def test_not_reverted(self):
        """Test that a split-config conversion is left out of the revert"""
        verdicts = {fdiff.path: drift.classify(fdiff, [], None, {'TEXT_BASE'})
                    for fdiff in self.fdiffs}
        patch = drift.build_patch(self.fdiffs, verdicts)
        self.assertIn('+\treturn CONFIG_SYS_MALLOC_LEN + 1;', patch)
        self.assertIn('+Use IS_ENABLED(CONFIG_FOO) here', patch)
        self.assertIn('+\tdefault 0x3000', patch)
        for text in ('NET_LWIP', 'PHASE_', 'TEXT_BASE'):
            self.assertNotIn(text, patch)


class TestDriftBuildPatch(unittest.TestCase):
    """Tests for building the patch which reverts drift"""

    def setUp(self):
        """Set up test fixtures"""
        self.fdiffs = drift.parse_diff(DRIFT_DIFF)

    def test_nothing_to_do(self):
        """Test that a tree with no drift produces no patch"""
        verdicts = {fdiff.path: [drift.Verdict(hunk, drift.WANTED, 'x')
                                 for hunk in fdiff.hunks]
                    for fdiff in self.fdiffs}
        self.assertEqual(drift.build_patch(self.fdiffs, verdicts), '')

    def test_only_drift_hunks(self):
        """Test that only the drift hunks appear in the patch"""
        verdicts = {}
        for fdiff in self.fdiffs:
            verdicts[fdiff.path] = [
                drift.Verdict(hunk, drift.WANTED, 'x')
                for hunk in fdiff.hunks]
        vid = 'drivers/video/vid.c'
        hunk = self.fdiffs[1].hunks[1]
        verdicts[vid][1] = drift.Verdict(hunk, drift.DRIFT, None)

        patch = drift.build_patch(self.fdiffs, verdicts)
        self.assertIn('diff --git a/drivers/video/vid.c', patch)
        self.assertIn('/* end */', patch)
        # The wanted hunk in the same file must not be reverted
        self.assertNotIn('debug("hello', patch)
        self.assertNotIn('README', patch)
        self.assertTrue(patch.endswith('\n'))


class TestDriftGroupByArea(unittest.TestCase):
    """Tests for grouping drifted files by area of the tree"""

    def test_group(self):
        """Test that files are grouped by a sensible area"""
        areas = drift.group_by_area([
            'README', 'arch/arm/dts/k3.dtsi', 'arch/arm/cpu/cpu.c',
            'arch/riscv/lib/boot.c', 'lib/efi_loader/efi.c', 'cmd/gpt.c'])
        self.assertEqual(list(areas), [
            'README', 'arch/arm', 'arch/riscv', 'cmd', 'lib'])
        self.assertEqual(areas['arch/arm'],
                         ['arch/arm/cpu/cpu.c', 'arch/arm/dts/k3.dtsi'])
        self.assertEqual(areas['lib'], ['lib/efi_loader/efi.c'])


# Hashes for the mocked history: one commit cherry-picked from upstream and
# one written downstream
DRIFT_CHERRY = 'c' * 40
DRIFT_DOWN = 'd' * 40

# The upstream commit which the cherry-pick came from, and one which no
# tracked source has, so that a pick naming it is an orphan
DRIFT_UPSTREAM = 'e' * 40
DRIFT_GONE = 'f' * 40

# 'git log --format=@%H --name-only': the cherry-pick touched README, the
# downstream commit touched the video driver
DRIFT_LOG = f'@{DRIFT_CHERRY}\nREADME\n\n@{DRIFT_DOWN}\ndrivers/video/vid.c\n'

# 'git log --format=%H%x00%B%x01': the cherry-pick records where it came
# from, the downstream commit records nothing
DRIFT_BODIES = (f'{DRIFT_CHERRY}\x00A pick\n\n'
                f'(cherry picked from commit {DRIFT_UPSTREAM})\n\x01'
                f'{DRIFT_DOWN}\x00Downstream work\n\x01')

# 'git rev-list <source>': only the upstream commit is reachable
DRIFT_REVLIST = f'{DRIFT_UPSTREAM}\n'

# 'git blame --porcelain': the downstream commit wrote line 13, the
# cherry-pick left line 34
DRIFT_BLAME = (f'{DRIFT_DOWN} 13 13 1\n\tdebug("hello");\n'
               f'{DRIFT_CHERRY} 34 34 1\n\t/* end */\n')


class TestDriftCommands(unittest.TestCase):
    """Tests for the drift, drift-accept and drift-fix commands"""

    def setUp(self):
        """Set up test fixtures"""
        fd, self.db_path = tempfile.mkstemp(suffix='.db')
        os.close(fd)
        os.unlink(self.db_path)
        self.old_db_fname = control.DB_FNAME
        control.DB_FNAME = self.db_path
        database.Database.instances.clear()

        self.tmpdir = tempfile.mkdtemp()
        self.accept_file = os.path.join(self.tmpdir, '.pickman-diverge')
        self.old_accept = drift.ACCEPT_FILE
        drift.ACCEPT_FILE = self.accept_file

        with terminal.capture():
            dbs = database.Database(self.db_path)
            dbs.start()
            dbs.source_set('us/master', 'a' * 40)
            dbs.commit()
            dbs.close()
        database.Database.instances.clear()

        # The diff from upstream, and whether the tree has a split config
        self.diff = DRIFT_DIFF
        self.split = False
        command.TEST_RESULT = self._handle_git

    def tearDown(self):
        """Clean up test fixtures"""
        command.TEST_RESULT = None
        control.DB_FNAME = self.old_db_fname
        drift.ACCEPT_FILE = self.old_accept
        if os.path.exists(self.db_path):
            os.unlink(self.db_path)
        shutil.rmtree(self.tmpdir)
        database.Database.instances.clear()

    def _handle_git(self, pipe_list=None, **_):
        """Answer the git commands which the drift code runs"""
        args = list(pipe_list[0])[1:]
        if args[0] == 'show':
            # include/linux/kconfig.h, which only defines CONFIG_IS_ENABLED()
            # without a split config
            return command.CommandResult(
                stdout=f"#define {'' if self.split else 'CONFIG_'}IS_ENABLED(x)")
        if args[0] == 'grep':
            return command.CommandResult(stdout='config PPL_TEXT_BASE\n')
        if args[0] == 'merge-base':
            return command.CommandResult(stdout='f' * 40)
        if args[0] == 'rev-parse':
            # An explicit --upstream commit is validated with rev-parse
            return command.CommandResult(return_code=0)
        if args[0] == 'rev-list':
            return command.CommandResult(stdout=DRIFT_REVLIST)
        if args[0] == 'log':
            if any('%x00' in a for a in args):
                return command.CommandResult(stdout=DRIFT_BODIES)
            if '--grep' in args:
                return command.CommandResult(stdout=f'{DRIFT_CHERRY}\n')
            return command.CommandResult(stdout=DRIFT_LOG)
        if args[0] == 'diff':
            return command.CommandResult(stdout=self.diff.encode('utf-8'))
        if args[0] == 'blame':
            return command.CommandResult(stdout=DRIFT_BLAME.encode('utf-8'))
        raise ValueError(f'Unexpected git command: {args}')

    @staticmethod
    def _drift_args(**kwargs):
        """Build the arguments for the drift command

        The fixtures below check the shallow classification, so the helper
        defaults to shallow even though the command line defaults to deep.
        """
        args = {'cmd': 'drift', 'source': 'us/master', 'branch': 'ci/master',
                'shallow': True, 'diff': False, 'list': False,
                'fingerprints': False, 'orphans': False, 'missing': False,
                'upstream': None}
        args.update(kwargs)
        return argparse.Namespace(**args)

    def test_downstream_commits(self):
        """Test finding the commits written downstream, not cherry-picked"""
        with terminal.capture():
            hashes, paths, orphans = control.drift_downstream_commits(
                'us/master', 'ci/master')
        self.assertEqual(hashes, {DRIFT_DOWN})
        self.assertEqual(paths, {'drivers/video/vid.c'})
        self.assertEqual(orphans, set())

    def test_cherry_picks(self):
        """Test that a pick whose upstream commit is known is genuine"""
        with terminal.capture():
            genuine, orphan = control.drift_cherry_picks('a..b', ['us/master'])
        self.assertEqual(genuine, {DRIFT_CHERRY})
        self.assertEqual(orphan, set())

    def test_cherry_picks_orphan(self):
        """Test that a pick from a series no source has is an orphan

        The commit records where it came from, but that commit is in no
        tracked source, so upstream has no such change and the work is
        downstream-only.
        """
        bodies = (f'{DRIFT_CHERRY}\x00A pick\n\n'
                  f'(cherry picked from commit {DRIFT_GONE})\n\x01')

        def handle(pipe_list=None, **_):
            args = list(pipe_list[0])[1:]
            if args[0] == 'rev-list':
                return command.CommandResult(stdout=DRIFT_REVLIST)
            if args[0] == 'rev-parse':
                return command.CommandResult(return_code=0)
            if args[0] == 'log':
                return command.CommandResult(stdout=bodies)
            raise ValueError(f'Unexpected git command: {args}')

        command.TEST_RESULT = handle
        with terminal.capture():
            genuine, orphan = control.drift_cherry_picks('a..b', ['us/master'])
        self.assertEqual(genuine, set())
        self.assertEqual(orphan, {DRIFT_CHERRY})

    def test_cherry_picks_abbreviated(self):
        """Test that a pick naming an abbreviated hash still resolves"""
        bodies = (f'{DRIFT_CHERRY}\x00A pick\n\n'
                  f'(cherry picked from commit {DRIFT_UPSTREAM[:11]})\n\x01')

        def handle(pipe_list=None, **_):
            args = list(pipe_list[0])[1:]
            if args[0] == 'rev-list':
                return command.CommandResult(stdout=DRIFT_REVLIST)
            if args[0] == 'rev-parse':
                return command.CommandResult(return_code=0)
            if args[0] == 'log':
                return command.CommandResult(stdout=bodies)
            raise ValueError(f'Unexpected git command: {args}')

        command.TEST_RESULT = handle
        with terminal.capture():
            genuine, orphan = control.drift_cherry_picks('a..b', ['us/master'])
        self.assertEqual(genuine, {DRIFT_CHERRY})
        self.assertEqual(orphan, set())

    def test_blame(self):
        """Test that blame maps a line to the downstream commit which wrote it

        The line left by the cherry-pick must not appear, since it is not a
        reason for the tree to differ from upstream.
        """
        with terminal.capture():
            blame = control.drift_blame('ci/master', 'drivers/video/vid.c',
                                        {DRIFT_DOWN})
        self.assertEqual(blame, {13: DRIFT_DOWN})

    def test_collect_base_from_db(self):
        """Test that with no override the tracked position is the base"""
        with terminal.capture():
            info = control.drift_collect(self._open_db(), 'us/master',
                                         'ci/master')
        self.assertEqual(info.base, 'a' * 40)

    def test_collect_base_override(self):
        """Test that an explicit base overrides the tracked position"""
        with terminal.capture():
            info = control.drift_collect(self._open_db(), 'us/master',
                                         'ci/master', base='b' * 40)
        self.assertEqual(info.base, 'b' * 40)

    def test_report_upstream_override(self):
        """Test that --upstream sets the comparison base in the report"""
        with terminal.capture() as (stdout, _):
            ret = control.do_pickman(self._drift_args(upstream='b' * 40))
        self.assertEqual(ret, 1)
        self.assertIn('Comparing with upstream ' + 'b' * 12,
                      stdout.getvalue())

    def test_report(self):
        """Test the report: a file no downstream commit touched is drift"""
        with terminal.capture() as (stdout, _):
            ret = control.do_pickman(self._drift_args())
        out = stdout.getvalue()
        self.assertEqual(ret, 1)
        self.assertIn('4 file(s) differ from upstream', out)
        # README and tools/old.c are drift; the video driver is not looked
        # inside, so its 2 hunks are taken as wanted
        self.assertIn('2 hunk(s) wanted', out)
        # tools/old.c is a whole file upstream has, reported apart from drift
        self.assertIn('1 file(s) upstream has which this tree never received',
                      out)
        self.assertIn('1 hunk(s) of drift in 2 file(s), 25% of divergence',
                      out)

    def test_report_split(self):
        """Test that the report counts the split-config conversions apart"""
        with terminal.capture() as (stdout, _):
            control.do_pickman(self._drift_args())
        self.assertNotIn('split config', stdout.getvalue())

        self.diff = DRIFT_DIFF + SPLIT_DIFF
        with terminal.capture() as (stdout, _):
            control.do_pickman(self._drift_args())
        out = stdout.getvalue()
        self.assertIn('9 file(s) differ from upstream', out)
        self.assertNotIn('split config', out)
        self.assertIn('10 hunk(s) of drift in 7 file(s)', out)

        self.split = True
        with terminal.capture() as (stdout, _):
            ret = control.do_pickman(self._drift_args())
        out = stdout.getvalue()
        self.assertEqual(ret, 1)
        self.assertIn('  6 hunk(s) only adapt upstream to the split config, so '
                      'they say the same as upstream\n', out)
        self.assertIn('4 hunk(s) of drift in 5 file(s)', out)

    def test_report_deep(self):
        """Test that a deep report finds drift inside a downstream file"""
        with terminal.capture() as (stdout, _):
            ret = control.do_pickman(self._drift_args(shallow=False))
        out = stdout.getvalue()
        self.assertEqual(ret, 1)
        # Blame shows the downstream commit wrote only the first hunk, so the
        # second one is drift
        self.assertIn('1 hunk(s) wanted', out)
        self.assertIn('2 hunk(s) of drift in 3 file(s), 50% of divergence',
                      out)

    def test_report_list(self):
        """Test that the list shows each drifted file, worst first"""
        with terminal.capture() as (stdout, _):
            control.do_pickman(self._drift_args(list=True))
        out = stdout.getvalue()
        self.assertIn('README', out)
        self.assertIn('binary', out)
        self.assertLess(out.index('1 hunk(s)  README'), out.index('binary'))

    def test_report_shallow_note(self):
        """Test that a shallow run says how many files it did not look inside

        The video driver is touched downstream, so a shallow run takes it as
        wanted without blaming it, and should say so.
        """
        with terminal.capture() as (stdout, _):
            control.do_pickman(self._drift_args())
        self.assertIn('1 file(s) which downstream commits touch were taken '
                      'as wanted', stdout.getvalue())

    def test_report_no_shallow_note_when_deep(self):
        """Test that a deep run has nothing to say about skipped files"""
        with terminal.capture() as (stdout, _):
            control.do_pickman(self._drift_args(shallow=False))
        self.assertNotIn('without being looked inside', stdout.getvalue())

    def _handle_git_deleted(self, pipe_list=None, **_):
        """Answer git so the downstream commit touches the deleted file"""
        args = list(pipe_list[0])[1:]
        if args[0] == 'log' and '--name-only' in args:
            return command.CommandResult(
                stdout=f'@{DRIFT_CHERRY}\nREADME\n\n@{DRIFT_DOWN}\n'
                       'tools/old.c\n')
        return self._handle_git(pipe_list=pipe_list)

    def test_report_deleted_not_blamed(self):
        """Test that a file deleted downstream is reported as such

        Blame cannot say who removed a file, so its hunks are taken as
        wanted.  That is nothing to do with a shallow run, so the advice to
        drop '-s' must not be given for it.
        """
        command.TEST_RESULT = self._handle_git_deleted
        with terminal.capture() as (stdout, _):
            control.do_pickman(self._drift_args(shallow=False))
        out = stdout.getvalue()
        self.assertIn('1 file(s) deleted downstream cannot be blamed', out)
        self.assertNotIn("drop '-s'", out)

    def test_report_deleted_listed(self):
        """Test that a file deleted downstream is listed, not left invisible"""
        command.TEST_RESULT = self._handle_git_deleted
        with terminal.capture() as (stdout, _):
            control.do_pickman(self._drift_args(shallow=False, list=True))
        self.assertIn('deleted  tools/old.c', stdout.getvalue())

    def test_report_unambiguous(self):
        """Test that the report calls out drift which cannot be wanted

        A deep run finds drift in the video driver, which a downstream commit
        has touched, so the certain drift is only part of the total.
        """
        with terminal.capture() as (stdout, _):
            control.do_pickman(self._drift_args(shallow=False))
        self.assertIn('no downstream commit has touched', stdout.getvalue())

    def test_report_orphans_listed(self):
        """Test that -o lists the commits picked from an unmerged series"""
        bodies = (f'{DRIFT_CHERRY}\x00A pick\n\n'
                  f'(cherry picked from commit {DRIFT_GONE})\n\x01'
                  f'{DRIFT_DOWN}\x00Downstream work\n\x01')
        summary = f'{DRIFT_CHERRY[:11]} A pick'

        def handle(pipe_list=None, **_):
            args = list(pipe_list[0])[1:]
            if args[0] == 'log':
                if '--no-walk' in args:
                    return command.CommandResult(stdout=f'{summary}\n')
                if any('%x00' in arg for arg in args):
                    # The pick names a commit no source has, so it is an orphan
                    return command.CommandResult(stdout=bodies)
            return self._handle_git(pipe_list=pipe_list)

        command.TEST_RESULT = handle
        with terminal.capture() as (stdout, _):
            control.do_pickman(self._drift_args(orphans=True))
        out = stdout.getvalue()
        self.assertIn('1 commit(s) picked from a series no tracked source',
                      out)
        self.assertIn(summary, out)

    def test_absent_listed_apart(self):
        """Test that an absent file is listed apart from drift"""
        with terminal.capture():
            info = control.drift_collect(self._open_db(), 'us/master',
                                         'ci/master')
        self.assertEqual([p for p, _ in control.drift_absent_paths(info)],
                         ['tools/old.c'])
        # ...and is not in the drift list, so drift-fix leaves it alone
        self.assertNotIn('tools/old.c',
                         [p for p, _ in control.drift_paths(info)])

    def test_absent_not_in_revert_patch(self):
        """Test that a plain drift revert does not drag in absent files"""
        with terminal.capture():
            info = control.drift_collect(self._open_db(), 'us/master',
                                         'ci/master')
        patch = drift.build_patch(info.fdiffs, info.verdicts)
        self.assertNotIn('tools/old.c', patch)
        # Asking for them explicitly does include them
        patch = drift.build_patch(info.fdiffs, info.verdicts,
                                  (drift.ABSENT,))
        self.assertIn('tools/old.c', patch)

    def test_absent_commit_msg(self):
        """Test that restoring a file is described as such, not as drift"""
        with terminal.capture():
            info = control.drift_collect(self._open_db(), 'us/master',
                                         'ci/master')
        msg = control.drift_absent_msg('tools', ['tools/old.c'], info, {})
        self.assertTrue(msg.startswith('tools: Restore files which upstream '
                                       'has\n'))
        self.assertIn('never received them', msg)
        self.assertNotIn('crept in', msg)
        self.assertIn('Makefile or Kconfig entry', msg)

    def test_absent_commit_msg_names_parked(self):
        """Test that a parked commit which adds the file is named"""
        with terminal.capture():
            info = control.drift_collect(self._open_db(), 'us/master',
                                         'ci/master')
        reasons = {'tools/old.c': ('c' * 40, 'Add the tool')}
        msg = control.drift_absent_msg('tools', ['tools/old.c'], info,
                                       reasons)
        self.assertIn('parked as a conflict', msg)
        self.assertIn('Add the tool', msg)

    def test_report_fingerprints(self):
        """Test that -f lists the fingerprint which drift-accept -u takes"""
        with terminal.capture() as (stdout, _):
            control.do_pickman(self._drift_args(fingerprints=True))
        out = stdout.getvalue()
        fdiff = drift.parse_diff(DRIFT_DIFF)[0]
        self.assertIn(fdiff.hunks[0].fingerprint, out)
        self.assertIn('README', out)

    def test_select_paths(self):
        """Test that a glob narrows the files down"""
        with terminal.capture():
            info = control.drift_collect(self._open_db(), 'us/master',
                                         'ci/master')
        bad = control.drift_paths(info)
        got = control.drift_select(bad, info, ['README'], False)
        self.assertEqual([path for path, _ in got], ['README'])

    def test_select_unambiguous(self):
        """Test that -u keeps only files no downstream commit has touched"""
        with terminal.capture():
            info = control.drift_collect(self._open_db(), 'us/master',
                                         'ci/master')
        bad = [('README', 1), ('drivers/video/vid.c', 2)]
        got = control.drift_select(bad, info, None, True)
        # The video driver is touched downstream, so its drift might be wanted
        self.assertEqual([path for path, _ in got], ['README'])

    def test_report_diff(self):
        """Test that the patch shows the drift hunks"""
        with terminal.capture() as (stdout, _):
            control.do_pickman(self._drift_args(diff=True))
        out = stdout.getvalue()
        self.assertIn('diff --git a/README b/README', out)
        self.assertIn('+# SPDX-License-Identifier', out)

    def test_unknown_source(self):
        """Test that an unknown source is reported"""
        with terminal.capture() as (_, stderr):
            ret = control.do_pickman(self._drift_args(source='us/nope'))
        self.assertEqual(ret, 1)
        self.assertIn("Source 'us/nope' not found", stderr.getvalue())

    def test_accept(self):
        """Test recording a delta as intentional"""
        args = argparse.Namespace(cmd='drift-accept', path='README', hunk='*',
                                  message='Our fix for line 1')
        with terminal.capture() as (stdout, _):
            ret = control.do_pickman(args)
        self.assertEqual(ret, 0)
        self.assertIn('Accepted every hunk', stdout.getvalue())

        accepts = drift.read_accepts(tools.read_file(self.accept_file,
                                                     binary=False))
        self.assertEqual(accepts,
                         [drift.Accept('README', '*', 'Our fix for line 1')])

    def test_accept_hunk(self):
        """Test recording a single hunk as intentional"""
        args = argparse.Namespace(cmd='drift-accept', path='a/b.c',
                                  hunk='abc123def456', message='Wanted')
        with terminal.capture() as (stdout, _):
            ret = control.do_pickman(args)
        self.assertEqual(ret, 0)
        self.assertIn('Accepted hunk abc123def456', stdout.getvalue())

    def test_accept_twice(self):
        """Test that accepting the same delta again is refused"""
        args = argparse.Namespace(cmd='drift-accept', path='README', hunk='*',
                                  message='Our fix')
        with terminal.capture():
            control.do_pickman(args)
        with terminal.capture() as (_, stderr):
            ret = control.do_pickman(args)
        self.assertEqual(ret, 1)
        self.assertIn('is already accepted', stderr.getvalue())

    def _accept_args(self, **kwargs):
        """Build the arguments for a bulk drift-accept"""
        args = {'cmd': 'drift-accept', 'path': None, 'hunk': '*',
                'message': 'Ours', 'from_file': None, 'dry_run': False}
        args.update(kwargs)
        return argparse.Namespace(**args)

    def _path_list(self, *paths):
        """Write a file listing some paths, with a comment and a blank line"""
        fname = os.path.join(self.tmpdir, 'paths.txt')
        tools.write_file(fname, '# a comment\n\n' + '\n'.join(paths) + '\n',
                         binary=False)
        return fname

    def test_accept_from_file(self):
        """Test accepting many paths at once with one reason"""
        fname = self._path_list('configs/a_defconfig', 'configs/b_defconfig')
        with terminal.capture() as (stdout, _):
            ret = control.do_pickman(self._accept_args(from_file=fname))
        self.assertEqual(ret, 0)
        self.assertIn('Accepted every hunk in 2 path(s)', stdout.getvalue())

        accepts = drift.read_accepts(
            tools.read_file(self.accept_file, binary=False))
        self.assertEqual([ent.pattern for ent in accepts],
                         ['configs/a_defconfig', 'configs/b_defconfig'])
        self.assertEqual({ent.reason for ent in accepts}, {'Ours'})

    def test_accept_from_file_dry_run(self):
        """Test that a dry run changes nothing"""
        fname = self._path_list('configs/a_defconfig')
        with terminal.capture() as (stdout, _):
            ret = control.do_pickman(
                self._accept_args(from_file=fname, dry_run=True))
        self.assertEqual(ret, 0)
        self.assertIn('Would accept', stdout.getvalue())
        self.assertFalse(os.path.exists(self.accept_file))

    def test_accept_from_file_skips_known(self):
        """Test that a path already accepted is skipped, not an error"""
        fname = self._path_list('configs/a_defconfig', 'configs/b_defconfig')
        with terminal.capture():
            control.do_pickman(self._accept_args(from_file=fname))
        with terminal.capture() as (stdout, _):
            ret = control.do_pickman(self._accept_args(from_file=fname))
        self.assertEqual(ret, 0)
        self.assertIn('already accepted, skipped', stdout.getvalue())

    def test_accept_needs_one_of(self):
        """Test that a path and --from together are refused"""
        fname = self._path_list('configs/a_defconfig')
        with terminal.capture() as (_, stderr):
            ret = control.do_pickman(
                self._accept_args(path='README', from_file=fname))
        self.assertEqual(ret, 1)
        self.assertIn('either a path or --from', stderr.getvalue())

    def test_accept_needs_any(self):
        """Test that neither a path nor --from is refused"""
        with terminal.capture() as (_, stderr):
            ret = control.do_pickman(self._accept_args())
        self.assertEqual(ret, 1)
        self.assertIn('either a path or --from', stderr.getvalue())

    def test_accept_removes_drift(self):
        """Test that an accepted delta no longer counts as drift"""
        with terminal.capture():
            control.do_pickman(argparse.Namespace(
                cmd='drift-accept', path='README', hunk='*',
                message='Our fix'))
        with terminal.capture() as (stdout, _):
            control.do_pickman(self._drift_args())
        out = stdout.getvalue()
        self.assertIn('1 hunk(s) accepted', out)
        self.assertIn('0 hunk(s) of drift in 1 file(s)', out)

    def test_accept_binary(self):
        """Test that an accepted binary file no longer counts as drift"""
        with terminal.capture():
            control.do_pickman(argparse.Namespace(
                cmd='drift-accept', path='logo.bmp', hunk='*',
                message='Our logo'))
        with terminal.capture() as (stdout, _):
            control.do_pickman(self._drift_args(list=True))
        self.assertNotIn('logo.bmp', stdout.getvalue())

    def test_commit_msg(self):
        """Test the commit message which explains a revert"""
        with terminal.capture():
            info = control.drift_collect(self._open_db(), 'us/master',
                                         'ci/master')
        msg = control.drift_commit_msg('README', ['README'], info)
        self.assertTrue(msg.startswith(
            'README: Drop unintended deltas from upstream\n'))
        self.assertIn('no downstream commit accounts', msg)
        self.assertIn('This reverts 1 hunk(s) in 1 file(s):', msg)
        self.assertIn(' - README', msg)

    def _open_db(self):
        """Open the test database, ready for use"""
        database.Database.instances.clear()
        dbs = database.Database(self.db_path)
        dbs.start()
        self.addCleanup(dbs.close)
        return dbs


class TestSourcePosition(unittest.TestCase):
    """Tests for source_position()"""

    def setUp(self):
        self.orig_dir = os.getcwd()
        self.test_dir = tempfile.mkdtemp()
        _git_init(self.test_dir)
        self.dbs = database.Database(os.path.join(self.test_dir, 'test.db'))
        with terminal.capture():
            self.dbs.start()
        os.chdir(self.test_dir)

    def tearDown(self):
        os.chdir(self.orig_dir)
        self.dbs.close()
        database.Database.instances.clear()
        shutil.rmtree(self.test_dir)

    def _commit(self, name):
        """Add a commit touching a file of its own, returning its hash"""
        tools.write_file(os.path.join(self.test_dir, name), name,
                         binary=False)
        _git(self.test_dir, 'add', name)
        _git(self.test_dir, 'commit', '-q', '-m', name)
        return _git(self.test_dir, 'rev-parse', 'HEAD')

    def test_through_other_source(self):
        """Test reaching next's commits through main, which merges next"""
        base = self._commit('base')
        _git(self.test_dir, 'checkout', '-q', '-b', 'us/next')
        first = self._commit('first')
        _git(self.test_dir, 'checkout', '-q', '-b', 'us/main', base)
        self._commit('fix')
        _git(self.test_dir, 'merge', '-q', '--no-edit', 'us/next')
        main = _git(self.test_dir, 'rev-parse', 'HEAD')
        _git(self.test_dir, 'checkout', '-q', 'us/next')
        self._commit('second')

        # A source with no history in common, which is passed over
        _git(self.test_dir, 'checkout', '-q', '--orphan', 'other')
        other = self._commit('other')

        self.dbs.source_set('us/next', base)
        self.dbs.source_set('us/main', main)
        self.dbs.source_set('us/master', base)
        self.dbs.source_set('other', other)
        with terminal.capture():
            self.assertEqual((first, 'us/main'),
                             control.source_position(self.dbs, 'us/next'))

            # Main is ahead of where it meets next, so keeps its position
            self.assertEqual((main, None),
                             control.source_position(self.dbs, 'us/main'))

            # Only the commit added to next since main merged it is left
            self.assertEqual((0, 1), control.status_backlog(first, 'us/next'))

    def test_unknown(self):
        """Test a source which is not tracked"""
        self.assertEqual((None, None),
                         control.source_position(self.dbs, 'us/next'))


class TestStatus(unittest.TestCase):
    """Tests for the status command"""

    def setUp(self):
        """Set up test fixtures"""
        fd, self.db_path = tempfile.mkstemp(suffix='.db')
        os.close(fd)
        os.unlink(self.db_path)
        self.old_db_fname = control.DB_FNAME
        control.DB_FNAME = self.db_path
        database.Database.instances.clear()

        self.tmpdir = tempfile.mkdtemp()
        self.old_accept = drift.ACCEPT_FILE
        drift.ACCEPT_FILE = os.path.join(self.tmpdir, '.pickman-diverge')

        with terminal.capture():
            dbs = database.Database(self.db_path)
            dbs.start()
            dbs.source_set('us/master', 'a' * 40)
            dbs.commit()
            dbs.close()
        database.Database.instances.clear()

        command.TEST_RESULT = self._handle_git

    def tearDown(self):
        """Clean up test fixtures"""
        command.TEST_RESULT = None
        control.DB_FNAME = self.old_db_fname
        drift.ACCEPT_FILE = self.old_accept
        if os.path.exists(self.db_path):
            os.unlink(self.db_path)
        shutil.rmtree(self.tmpdir)
        database.Database.instances.clear()

    def _handle_git(self, pipe_list=None, **_):
        """Answer the git commands which status and drift run"""
        args = list(pipe_list[0])[1:]
        if args[0] == 'show':
            # There is no include/linux/kconfig.h, so no split config
            return command.CommandResult(return_code=128)
        if args[0] == 'rev-list':
            if '--count' not in args:
                # Walking a source to resolve cherry-picks
                return command.CommandResult(stdout=DRIFT_REVLIST)
            # First-parent merges give the series count, non-merges the commits
            return command.CommandResult(
                stdout='7\n' if '--merges' in args else '123\n')
        if args[0] == 'merge-base':
            return command.CommandResult(stdout='f' * 40)
        if args[0] == 'rev-parse':
            return command.CommandResult(return_code=0)
        if args[0] == 'log':
            if any('%x00' in a for a in args):
                return command.CommandResult(stdout=DRIFT_BODIES)
            if '-1' in args:
                return command.CommandResult(stdout='abc1234 A subject')
            if '--grep' in args:
                return command.CommandResult(stdout=f'{DRIFT_CHERRY}\n')
            return command.CommandResult(stdout=DRIFT_LOG)
        if args[0] == 'diff':
            return command.CommandResult(stdout=DRIFT_DIFF.encode('utf-8'))
        if args[0] == 'blame':
            return command.CommandResult(stdout=DRIFT_BLAME.encode('utf-8'))
        raise ValueError(f'Unexpected git command: {args}')

    @staticmethod
    def _args(**kwargs):
        """Build the arguments for the status command

        Defaults to shallow so the fixtures below check the shallow output,
        even though the command line defaults to deep.
        """
        args = {'cmd': 'status', 'source': 'us/master', 'branch': 'ci/master',
                'shallow': True, 'upstream': None}
        args.update(kwargs)
        return argparse.Namespace(**args)

    def test_backlog_counts(self):
        """Test the series and commit counts from status_backlog()"""
        with terminal.capture():
            merges, commits = control.status_backlog('a' * 40, 'us/master')
        self.assertEqual(merges, 7)
        self.assertEqual(commits, 123)

    def test_status(self):
        """Test that status reports both the backlog and the drift"""
        with terminal.capture() as (stdout, _):
            ret = control.do_pickman(self._args())
        out = stdout.getvalue()
        self.assertEqual(ret, 0)
        self.assertIn('Pickman status: ci/master vs us/master', out)
        self.assertIn('7 series remaining (123 non-merge commits)', out)
        # Shallow: README and tools/old.c drift, plus the binary logo.bmp
        self.assertIn('4 file(s) differ from upstream', out)
        self.assertIn('1 spurious hunk(s) in 2 file(s) (shallow', out)
        self.assertIn('25% of the divergence is drift', out)

    def test_status_deep_default(self):
        """Test that the deep count is used when -s is not given

        Blame finds the second hunk of the video driver as drift, which the
        shallow run takes as wanted, so the deep count is higher.
        """
        with terminal.capture() as (stdout, _):
            ret = control.do_pickman(self._args(shallow=False))
        out = stdout.getvalue()
        self.assertEqual(ret, 0)
        self.assertIn('(this may take a while)', out)
        self.assertIn('2 spurious hunk(s) in 3 file(s) (deep)', out)
        self.assertIn('50% of the divergence is drift', out)

    def test_parse_default_is_deep(self):
        """Test that drift and status default to deep, with -s for shallow"""
        for cmd in ('drift', 'status'):
            self.assertFalse(pickman.parse_args([cmd, 'us/master']).shallow)
            self.assertTrue(
                pickman.parse_args([cmd, 'us/master', '-s']).shallow)

    def test_parse_upstream(self):
        """Test that --upstream parses on drift and status"""
        for cmd in ('drift', 'status'):
            args = pickman.parse_args([cmd, 'us/master', '--upstream', 'abc'])
            self.assertEqual(args.upstream, 'abc')
            self.assertIsNone(pickman.parse_args([cmd, 'us/master']).upstream)

    def test_resolve_compare_none(self):
        """Test that with no override the base is None (use the database)"""
        with terminal.capture():
            branch, base = control.resolve_compare(self._args())
        self.assertEqual(branch, 'ci/master')
        self.assertIsNone(base)

    def test_resolve_compare_upstream(self):
        """Test that a valid --upstream is passed through"""
        command.TEST_RESULT = command.CommandResult(return_code=0)
        with terminal.capture():
            branch, base = control.resolve_compare(self._args(upstream='abc1'))
        self.assertEqual(base, 'abc1')
        self.assertEqual(branch, 'ci/master')

    def test_resolve_compare_bad_upstream(self):
        """Test that an unresolvable --upstream is an error"""
        command.TEST_RESULT = command.CommandResult(return_code=1)
        with terminal.capture():
            with self.assertRaises(ValueError):
                control.resolve_compare(self._args(upstream='nope'))

    def test_drift_percent(self):
        """Test the drift percentage of the divergence"""
        self.assertEqual(control.drift_percent(
            {drift.WANTED: 3, drift.ACCEPTED: 0, drift.DRIFT: 1}), 25.0)
        self.assertEqual(control.drift_percent(
            {drift.WANTED: 1, drift.ACCEPTED: 1, drift.DRIFT: 2}), 50.0)
        # No hunks at all must not divide by zero
        self.assertEqual(control.drift_percent(
            {drift.WANTED: 0, drift.ACCEPTED: 0, drift.DRIFT: 0}), 0.0)

    def test_status_through_other_source(self):
        """Test that status measures from where another source has got to"""
        with terminal.capture():
            dbs = database.Database(self.db_path)
            dbs.start()
            dbs.source_set('us/main', 'b' * 40)
            dbs.commit()
            dbs.close()
        database.Database.instances.clear()
        with terminal.capture() as (stdout, _):
            ret = control.do_pickman(self._args())
        self.assertEqual(ret, 0)
        out = stdout.getvalue()
        self.assertIn('(reached through us/main; own position: abc1234 A '
                      'subject)', out)

        # The upstream-status page takes the first 'source position:' line
        self.assertEqual(1, out.count('source position:'))

        # Drift compares against the same position, where main meets this
        # source, not against this source's own one
        diffs = []

        def handle(pipe_list=None, **kwargs):
            args = list(pipe_list[0])[1:]
            if args[0] == 'diff':
                diffs.append(args)
            return self._handle_git(pipe_list, **kwargs)

        command.TEST_RESULT = handle
        with terminal.capture():
            dbs = database.Database(self.db_path)
            dbs.start()
            control.drift_collect(dbs, 'us/master', 'ci/master')
            dbs.close()
        self.assertEqual('f' * 40, diffs[0][-2])

    def test_status_unknown_source(self):
        """Test that an unknown source is reported"""
        with terminal.capture() as (_, stderr):
            ret = control.do_pickman(self._args(source='us/nope'))
        self.assertEqual(ret, 1)
        self.assertIn("Source 'us/nope' not found", stderr.getvalue())

    def _open_db(self):
        """Open the test database, ready for use"""
        database.Database.instances.clear()
        dbs = database.Database(self.db_path)
        dbs.start()
        self.addCleanup(dbs.close)
        return dbs

    def _add_conflicts(self, rows):
        """Add parked-conflict commits to the test database

        Args:
            rows (list of tuple): (chash, subject) pairs, inserted in order so
                the first gets the lowest id
        """
        database.Database.instances.clear()
        dbs = database.Database(self.db_path)
        dbs.start()
        sid = dbs.source_get_id('us/master')
        for chash, subject in rows:
            dbs.commit_add(chash, sid, subject, 'Me', status='conflict')
        dbs.commit()
        dbs.close()
        database.Database.instances.clear()

    def test_status_parked_oldest_first(self):
        """Test that status_parked returns parked conflicts oldest first"""
        self._add_conflicts([('a' * 40, 'First commit'),
                             ('b' * 40, 'Merge a series'),
                             ('c' * 40, 'Third commit')])
        dbs = self._open_db()
        parked = control.status_parked(dbs, dbs.source_get_id('us/master'))
        self.assertEqual([p[1] for p in parked],
                         ['a' * 40, 'b' * 40, 'c' * 40])
        self.assertEqual(parked[0][2], 'First commit')

    def test_parked_warning(self):
        """Test the one-line parked-conflict warning"""
        self.assertIsNone(control.parked_warning('us/next', []))
        warn = control.parked_warning(
            'us/next', [(1, 'a', 'A fix'), (2, 'b', 'Merge a series')])
        self.assertIn('2 parked conflict(s) for us/next', warn)
        self.assertIn('1 merges', warn)
        self.assertIn("run 'pickman status us/next'", warn)

    def test_status_shows_parked(self):
        """Test that status makes the parked-conflict backlog loud"""
        self._add_conflicts([('a' * 40, 'An old fix'),
                             ('b' * 40, 'Merge a series')])
        with terminal.capture() as (stdout, _):
            ret = control.do_pickman(self._args())
        out = stdout.getvalue()
        self.assertEqual(ret, 0)
        self.assertIn('Parked conflicts (tried, not landed):', out)
        self.assertIn('2 commit(s) parked as conflict, 1 of them merges', out)
        self.assertIn('An old fix', out)

    def test_status_no_parked(self):
        """Test that the parked section is absent when nothing is parked"""
        with terminal.capture() as (stdout, _):
            ret = control.do_pickman(self._args())
        self.assertEqual(ret, 0)
        self.assertNotIn('Parked conflicts', stdout.getvalue())

    def test_step_warns_parked(self):
        """Test that a step run ends with the parked-conflict warning"""
        self._add_conflicts([('a' * 40, 'A fix'), ('b' * 40, 'Merge series')])
        dbs = self._open_db()
        args = argparse.Namespace(cmd='step', source='us/master')
        with mock.patch.object(control, '_do_step', return_value=0):
            with terminal.capture() as (_, stderr):
                ret = control.do_step(args, dbs)
        self.assertEqual(ret, 0)
        self.assertIn('2 parked conflict(s) for us/master', stderr.getvalue())
        self.assertNotIn('not in a merge request', stderr.getvalue())

    def test_step_reports_unpushed(self):
        """Test that each round says when commits are picked but unpushed"""
        self._add_conflicts([('a' * 40, 'A fix')])
        dbs = self._open_db()
        dbs.commit_add('b' * 40, dbs.source_get_id('us/master'), 'Lost',
                       'Me', status='unpushed')
        dbs.commit()
        args = argparse.Namespace(cmd='step', source='us/master')
        with mock.patch.object(control, '_do_step', return_value=0):
            with terminal.capture() as (_, stderr):
                control.do_step(args, dbs)
        self.assertIn('2 parked conflict(s) for us/master', stderr.getvalue())
        self.assertIn('1 commit(s) for us/master are picked but not in a '
                      'merge request, since a push failed - run '
                      "'pickman parked us/master --retry --push' to try "
                      'them again', stderr.getvalue())


class TestParked(unittest.TestCase):
    """Tests for the parked command and retrying parked conflicts"""

    def setUp(self):
        """Set up test fixtures"""
        fd, self.db_path = tempfile.mkstemp(suffix='.db')
        os.close(fd)
        os.unlink(self.db_path)
        self.old_db_fname = control.DB_FNAME
        control.DB_FNAME = self.db_path
        database.Database.instances.clear()
        self.head = 'work'

        with terminal.capture():
            dbs = database.Database(self.db_path)
            dbs.start()
            dbs.source_set('us/master', 'a' * 40)
            dbs.commit()
            dbs.close()
        database.Database.instances.clear()

    def tearDown(self):
        """Clean up test fixtures"""
        command.TEST_RESULT = None
        control.DB_FNAME = self.old_db_fname
        if os.path.exists(self.db_path):
            os.unlink(self.db_path)
        database.Database.instances.clear()

    def _add(self, rows):
        """Add parked-conflict commits to the test database"""
        database.Database.instances.clear()
        dbs = database.Database(self.db_path)
        dbs.start()
        sid = dbs.source_get_id('us/master')
        for chash, subject in rows:
            dbs.commit_add(chash, sid, subject, 'Me', status='conflict')
        dbs.commit()
        dbs.close()
        database.Database.instances.clear()

    @staticmethod
    def _args(**kwargs):
        """Build the arguments for the parked command"""
        args = {'cmd': 'parked', 'source': 'us/master', 'branch': 'ci/master',
                'retry': False, 'dry_run': False, 'push': False,
                'remote': 'ci', 'target': 'master'}
        args.update(kwargs)
        return argparse.Namespace(**args)

    def _mock_git(self, applies):
        """Answer git so that only some commits cherry-pick cleanly

        Args:
            applies (set of str): Hashes which apply without conflict
        """
        self.picked = []

        def handle(pipe_list=None, **_):
            args = list(pipe_list[0])[1:]
            if args[0] == 'status':
                return command.CommandResult(stdout='')
            if args[:2] == ['rev-parse', '--abbrev-ref']:
                return command.CommandResult(stdout=f'{self.head}\n')
            if args[0] == 'rev-parse':
                return command.CommandResult(stdout='drift\n', return_code=0)
            if args[0] == 'checkout':
                self.head = args[2] if args[1] == '-b' else args[1]
            if args[0] in ('branch', 'checkout'):
                return command.CommandResult()
            if args[0] == 'cherry-pick':
                chash = args[-1]
                self.picked.append(chash)
                if chash in applies:
                    return command.CommandResult()
                raise command.CommandExc('conflict',
                                         command.CommandResult(return_code=1))
            return command.CommandResult()

        command.TEST_RESULT = handle

    def test_none_parked(self):
        """Test that a source with nothing parked passes as a check"""
        with terminal.capture() as (stdout, _):
            ret = control.do_pickman(self._args())
        self.assertEqual(ret, 0)
        self.assertIn('No parked conflicts', stdout.getvalue())

    def test_list_and_exit_code(self):
        """Test that parked commits are listed and the exit code is 1

        A non-zero exit lets this be used as a check, so that a backlog
        cannot sit unnoticed.
        """
        self._add([('a' * 40, 'An old fix'), ('b' * 40, 'Merge a series')])
        with terminal.capture() as (stdout, _):
            ret = control.do_pickman(self._args())
        out = stdout.getvalue()
        self.assertEqual(ret, 1)
        self.assertIn('2 parked conflict(s) for us/master, 1 of them merges',
                      out)
        self.assertIn('An old fix', out)

    def test_retry_applies_some(self):
        """Test that a commit which now applies is picked and recorded"""
        self._add([('a' * 40, 'Now applies'), ('b' * 40, 'Still broken')])
        self._mock_git({'a' * 40})
        with terminal.capture() as (stdout, _):
            ret = control.do_pickman(self._args(retry=True))
        out = stdout.getvalue()
        self.assertEqual(ret, 1)  # one still conflicts
        self.assertIn('1 now apply cleanly, 1 still conflict', out)
        self.assertIn('applies: #1 Now applies', out)
        self.assertIn('Created branch parked-retry; the commits stay parked '
                      "until it is in a merge request, e.g. with '--push'",
                      out)

        # Nothing is applied until it is in a merge request
        dbs = self._open()
        self.assertEqual(dbs.commit_get('a' * 40)[6], 'conflict')
        self.assertEqual(dbs.commit_get('b' * 40)[6], 'conflict')

    def _open(self):
        """Open the test database, ready for use"""
        database.Database.instances.clear()
        dbs = database.Database(self.db_path)
        dbs.start()
        self.addCleanup(dbs.close)
        return dbs

    def test_retry_push(self):
        """Test that a retry pushed to a merge request is applied"""
        self._add([('a' * 40, 'Now applies'), ('b' * 40, 'Still broken')])
        self._mock_git({'a' * 40})
        heads = []

        def mock_push(*_):
            heads.append(self.head)
            return MR_URL

        with mock.patch.object(gitlab, 'push_and_create_mr',
                               side_effect=mock_push) as push:
            with terminal.capture():
                ret = control.do_pickman(self._args(retry=True, push=True))
        self.assertEqual(ret, 1)  # one still conflicts
        self.assertEqual('parked-retry', push.call_args[0][1])

        # Only HEAD can be pushed, so the retry branch must be checked out
        # for the push, with the original branch back afterwards
        self.assertEqual(['parked-retry'], heads)
        self.assertEqual('work', self.head)

        dbs = self._open()
        rec = dbs.commit_get('a' * 40)
        self.assertEqual('applied', rec[6])
        self.assertEqual(dbs.mergereq_get(5)[0], rec[3])
        self.assertEqual(dbs.commit_get('b' * 40)[6], 'conflict')

    def test_retry_push_fails(self):
        """Test that a retry which cannot be pushed stays parked"""
        self._add([('a' * 40, 'Now applies')])
        self._mock_git({'a' * 40})
        with mock.patch.object(gitlab, 'push_and_create_mr',
                               return_value=None):
            with terminal.capture() as (_, stderr):
                ret = control.do_pickman(self._args(retry=True, push=True))
        self.assertEqual(ret, 1)
        self.assertIn('Cannot push parked-retry or create its merge request '
                      '(see the error above), so the commits stay parked',
                      stderr.getvalue())
        self.assertEqual(self._open().commit_get('a' * 40)[6], 'conflict')

    def test_retry_unpushed(self):
        """Test retrying commits which were picked but never pushed

        The retry has no agent, so one which needed the agent's work on a
        conflict conflicts again, and is then parked as a conflict.
        """
        database.Database.instances.clear()
        dbs = database.Database(self.db_path)
        dbs.start()
        sid = dbs.source_get_id('us/master')
        dbs.commit_add('a' * 40, sid, 'Applies', 'Me', status='unpushed')
        dbs.commit_add('b' * 40, sid, 'Needed the agent', 'Me',
                       status='unpushed')
        dbs.commit_add('c' * 40, sid, 'Merge a series', 'Me',
                       status='unpushed')
        dbs.commit_add('d' * 40, sid, 'Merge a conflict', 'Me',
                       status='conflict')
        dbs.commit()
        dbs.close()
        database.Database.instances.clear()

        self._mock_git({'a' * 40})
        with mock.patch.object(gitlab, 'push_and_create_mr',
                               return_value=MR_URL):
            with terminal.capture() as (stdout, _):
                ret = control.do_pickman(self._args(retry=True, push=True))
        self.assertEqual(ret, 1)
        self.assertIn('4 parked conflict(s) for us/master', stdout.getvalue())
        dbs = self._open()
        self.assertEqual(dbs.commit_get('a' * 40)[6], 'applied')
        self.assertEqual(dbs.commit_get('b' * 40)[6], 'conflict')

        # An unpushed merge goes into the merge request, since it would
        # otherwise stay unpushed for good
        rec = dbs.commit_get('c' * 40)
        self.assertEqual('applied', rec[6])
        self.assertEqual(dbs.mergereq_get(5)[0], rec[3])
        self.assertEqual(dbs.commit_get('d' * 40)[6], 'conflict')

    def test_retry_split_config(self):
        """Test that a retry adapts each commit to a split config"""
        self._add([('a' * 40, 'Now applies'), ('b' * 40, 'Still broken')])
        self._mock_git({'a' * 40})
        note = ('### Split config\nStill needs adapting:\n'
                '- doc/a.rst:1 (not code, so not converted): '
                'CONFIG_IS_ENABLED() FOO\n')
        with mock.patch.object(control, 'uses_split_config',
                               return_value=True), \
             mock.patch.object(control, 'split_amend', return_value=(
                 '[pickman] convert to per-phase config macros')) as amend, \
             mock.patch.object(control, 'split_note',
                               return_value=note) as split_note, \
             mock.patch.object(gitlab, 'push_and_create_mr',
                               return_value=MR_URL) as push:
            with terminal.capture() as (stdout, _):
                control.do_pickman(self._args(retry=True, push=True))
        amend.assert_called_once_with()
        self.assertIn(f"#1 {'a' * 11}: [pickman] convert to per-phase config "
                      'macros', stdout.getvalue())
        split_note.assert_called_once_with('ci/master', 'parked-retry')
        self.assertTrue(push.call_args[0][4].endswith(
            f"- {'a' * 11} Now applies\n\n{note}"))

        # A dry run keeps nothing, so adapts nothing
        self._mock_git({'b' * 40})
        with mock.patch.object(control, 'uses_split_config',
                               return_value=True), \
             mock.patch.object(control, 'split_amend') as amend:
            with terminal.capture() as (stdout, _):
                control.do_pickman(self._args(retry=True, dry_run=True))
        self.assertIn('1 now apply cleanly', stdout.getvalue())
        amend.assert_not_called()

    def test_retry_all_apply(self):
        """Test that clearing the backlog gives a passing exit code"""
        self._add([('a' * 40, 'One'), ('b' * 40, 'Two')])
        self._mock_git({'a' * 40, 'b' * 40})
        with terminal.capture() as (stdout, _):
            ret = control.do_pickman(self._args(retry=True))
        self.assertEqual(ret, 0)
        self.assertIn('2 now apply cleanly, 0 still conflict',
                      stdout.getvalue())

    def test_retry_skips_merges(self):
        """Test that a merge is left alone, since it carries no change"""
        self._add([('a' * 40, 'Merge a series'), ('b' * 40, 'A fix')])
        self._mock_git({'b' * 40})
        with terminal.capture() as (stdout, _):
            control.do_pickman(self._args(retry=True))
        self.assertIn('ignoring 1 merge(s)', stdout.getvalue())
        # Only the non-merge was attempted
        self.assertEqual(self.picked, ['b' * 40])

    def test_retry_dry_run_keeps_nothing(self):
        """Test that a dry run reports but changes nothing"""
        self._add([('a' * 40, 'Now applies')])
        self._mock_git({'a' * 40})
        with terminal.capture() as (stdout, _):
            control.do_pickman(self._args(retry=True, dry_run=True))
        self.assertIn('Dry run, so nothing was kept', stdout.getvalue())

        database.Database.instances.clear()
        dbs = database.Database(self.db_path)
        dbs.start()
        self.addCleanup(dbs.close)
        self.assertEqual(dbs.commit_get('a' * 40)[6], 'conflict')

    def test_retry_missing_commit(self):
        """Test that a commit gone from the repo stays parked"""
        self._add([('a' * 40, 'Vanished')])

        def handle(pipe_list=None, **_):
            args = list(pipe_list[0])[1:]
            if args[0] == 'status':
                return command.CommandResult(stdout='')
            if args[0] == 'rev-parse':
                # --verify of the commit fails; the branch lookup succeeds
                if any('^{commit}' in arg for arg in args):
                    return command.CommandResult(return_code=1)
                return command.CommandResult(stdout='drift\n')
            return command.CommandResult()

        command.TEST_RESULT = handle
        with terminal.capture() as (stdout, stderr):
            ret = control.do_pickman(self._args(retry=True))
        self.assertEqual(ret, 1)
        self.assertIn('gone from the repo', stderr.getvalue())
        self.assertIn('0 now apply cleanly, 1 still conflict',
                      stdout.getvalue())

    def test_retry_needs_clean_tree(self):
        """Test that a dirty working tree stops a retry"""
        self._add([('a' * 40, 'A fix')])
        command.TEST_RESULT = command.CommandResult(stdout=' M foo.c\n')
        with terminal.capture() as (_, stderr):
            ret = control.do_pickman(self._args(retry=True))
        self.assertEqual(ret, 1)
        self.assertIn('uncommitted changes', stderr.getvalue())


class TestParkedOverlap(unittest.TestCase):
    """Tests for spotting commits which touch parked-conflict files"""

    def tearDown(self):
        """Clean up test fixtures"""
        command.TEST_RESULT = None

    @staticmethod
    def _mock_files(files):
        """Answer 'git log --name-only' with the files each commit touches

        Args:
            files (dict): Maps commit hash to the list of paths it touches
        """
        def handle(pipe_list=None, **_):
            args = list(pipe_list[0])[1:]
            rng = args[-1]
            chash = rng.split('^')[0]
            paths = files.get(chash, [])
            out = f'@{chash}\n' + '\n'.join(paths) + '\n'
            return command.CommandResult(stdout=out)

        command.TEST_RESULT = handle

    def test_no_overlap(self):
        """Test that unrelated files give no overlap"""
        self._mock_files({'aaa': ['a.c'], 'bbb': ['b.c']})
        commits = [control.CommitInfo('bbb', 'bbb', 'Later', 'Me')]
        with terminal.capture():
            shared = control.parked_overlap([(1, 'aaa', 'Parked')], commits)
        self.assertEqual(shared, {})

    def test_overlap_found(self):
        """Test that a shared file names the parked commit which touches it

        This is the shape of the linker-script case: a parked commit adds an
        alignment, and a later commit moves that alignment about.  Applying
        the second without the first leaves the tree half-done.
        """
        self._mock_files({
            'aaa': ['arch/arm/cpu/u-boot-spl.lds', 'other.c'],
            'bbb': ['arch/arm/cpu/u-boot-spl.lds'],
        })
        commits = [control.CommitInfo('bbb', 'bbb', 'Remove rel.dyn', 'Me')]
        with terminal.capture():
            shared = control.parked_overlap(
                [(1, 'aaa', 'Update linker scripts')], commits)
        self.assertEqual(list(shared), ['arch/arm/cpu/u-boot-spl.lds'])
        self.assertEqual(shared['arch/arm/cpu/u-boot-spl.lds'],
                         [('aaa', 'Update linker scripts')])

    def test_nothing_parked(self):
        """Test that no parked conflicts means no work and no git calls"""
        commits = [control.CommitInfo('bbb', 'bbb', 'Later', 'Me')]
        self.assertEqual(control.parked_overlap([], commits), {})

    def test_note_empty(self):
        """Test that no overlap produces no note"""
        self.assertEqual(control.parked_overlap_note({}), '')

    def test_note_lists_parked_commit(self):
        """Test that the note names the parked commit and the shared files"""
        shared = {'a.c': [('a' * 40, 'Parked work')],
                  'b.c': [('a' * 40, 'Parked work')]}
        note = control.parked_overlap_note(shared)
        self.assertIn('parked conflicts also touch', note)
        self.assertIn('Parked work', note)
        self.assertIn('- a.c', note)
        self.assertIn('- b.c', note)


class TestEnsureMrPipeline(unittest.TestCase):
    """Tests for making sure a merge request has a pipeline which runs"""

    @staticmethod
    def _project(states):
        """Build a mock project whose pipelines read as given

        Args:
            states (list of tuple): (status, number of jobs) to report on
                each successive read of a pipeline

        Return:
            tuple: (project mock, merge request mock)
        """
        reads = iter(states)

        def get_pipeline(_):
            status, jobs = next(reads)
            pipeline = mock.Mock(status=status)
            pipeline.jobs.list.return_value = [mock.Mock()] * jobs
            return pipeline

        merge_req = mock.Mock(sha='abc')
        merge_req.pipelines.list.return_value = [
            mock.Mock(id=7, ref='refs/merge-requests/42/head', sha='abc')]
        project = mock.Mock()
        project.pipelines.get.side_effect = get_pipeline
        project.mergerequests.get.return_value = merge_req
        return project, merge_req

    def _run(self, project):
        """Run ensure_mr_pipeline() against a mock project"""
        glab = mock.Mock()
        glab.projects.get.return_value = project
        with mock.patch.object(gitlab, 'check_available',
                               return_value=True), \
             mock.patch.object(gitlab, 'get_token', return_value='tok'), \
             mock.patch.object(gitlab, 'get_remote_url',
                               return_value=TEST_SSH_URL), \
             mock.patch.object(gitlab, 'gitlab', create=True) as mod, \
             mock.patch.object(gitlab.time, 'sleep'):
            mod.Gitlab.return_value = glab
            with terminal.capture() as (_, stderr):
                ret = gitlab.ensure_mr_pipeline('ci', 42)
        return ret, stderr.getvalue()

    def test_pipeline_has_jobs(self):
        """Test that a pipeline with jobs is left alone"""
        project, merge_req = self._project([('running', 100)])
        ret, _ = self._run(project)
        self.assertTrue(ret)
        merge_req.pipelines.create.assert_not_called()

    def test_skipped_pipeline_retriggered(self):
        """Test that a skipped pipeline with no jobs causes another

        A ci.skip push processed after the merge request exists adds a
        skipped merge-request pipeline, which the merge request then shows
        as though nothing ran.
        """
        project, merge_req = self._project([('skipped', 0), ('created', 0),
                                            ('pending', 100)])
        ret, err = self._run(project)
        self.assertTrue(ret)
        merge_req.pipelines.create.assert_called_once()
        self.assertIn('was skipped with no jobs', err)

    def test_new_pipeline_not_retriggered(self):
        """Test that a pipeline still being set up is waited for

        A new pipeline can briefly list no jobs.  Taking that as empty starts
        another full pipeline on every look until the jobs appear.
        """
        project, merge_req = self._project([('created', 0)] * 5 +
                                           [('pending', 100)])
        ret, _ = self._run(project)
        self.assertTrue(ret)
        merge_req.pipelines.create.assert_not_called()

    def test_unreadable_pipeline(self):
        """Test that a pipeline which cannot be read is not taken as empty"""
        project, merge_req = self._project([])
        project.pipelines.get.side_effect = Exception('gone')
        ret, err = self._run(project)
        self.assertFalse(ret)
        merge_req.pipelines.create.assert_not_called()
        self.assertIn('Could not read pipeline 7', err)

    def test_push_pipeline_ignored(self):
        """Test that the skipped pipeline from pushing the branch is ignored

        It shares the merge request's commit, so it is listed with the merge
        request's pipelines, and it is there before GitLab creates the merge
        request's own.  It has no jobs, but that is no reason to trigger
        another pipeline when one is on its way.
        """
        push = mock.Mock(id=6, ref='cherry-abc', sha='abc')
        mr_pipe = mock.Mock(id=7, ref='refs/merge-requests/42/head',
                            sha='abc')
        project, merge_req = self._project([('running', 100)])
        merge_req.pipelines.list.side_effect = [[push], [mr_pipe, push]]
        ret, err = self._run(project)
        self.assertTrue(ret)
        merge_req.pipelines.create.assert_not_called()
        project.pipelines.get.assert_called_once_with(7)
        self.assertNotIn('no jobs', err)

    def test_older_pipeline_has_jobs(self):
        """Test that a skipped pipeline over one which runs is left alone

        When the ci.skip push of the branch is processed after the merge
        request exists, a skipped pipeline lands on top of the one which
        runs, as for !1666. Triggering another then runs two full pipelines
        at once.
        """
        project, merge_req = self._project([('skipped', 0), ('running', 143)])
        merge_req.pipelines.list.return_value = [
            mock.Mock(id=8, ref='refs/merge-requests/42/head', sha='abc'),
            mock.Mock(id=7, ref='refs/merge-requests/42/head', sha='abc')]
        ret, err = self._run(project)
        self.assertTrue(ret)
        merge_req.pipelines.create.assert_not_called()
        self.assertNotIn('no jobs', err)

    def test_old_head_ignored(self):
        """Test that a pipeline for an earlier head does not count"""
        project, merge_req = self._project([('skipped', 0), ('created', 0),
                                            ('pending', 100)])
        merge_req.pipelines.list.return_value = [
            mock.Mock(id=8, ref='refs/merge-requests/42/head', sha='abc'),
            mock.Mock(id=5, ref='refs/merge-requests/42/head', sha='old')]
        ret, _ = self._run(project)
        self.assertTrue(ret)
        merge_req.pipelines.create.assert_called_once()
        self.assertNotIn(mock.call(5), project.pipelines.get.call_args_list)

    def test_no_mr_pipeline_triggers_one(self):
        """Test that an MR which never gets a pipeline is given one"""
        project, merge_req = self._project([])
        merge_req.pipelines.list.return_value = [
            mock.Mock(id=6, ref='cherry-abc')]
        ret, err = self._run(project)
        self.assertFalse(ret)
        merge_req.pipelines.create.assert_called_once()
        project.pipelines.get.assert_not_called()
        self.assertIn('no pipeline after 120 seconds - triggering one', err)

    def test_is_mr_pipeline(self):
        """Test telling a merge request's pipeline from a branch's"""
        self.assertTrue(gitlab.is_mr_pipeline(
            mock.Mock(ref='refs/merge-requests/42/head')))
        self.assertFalse(gitlab.is_mr_pipeline(mock.Mock(ref='cherry-abc')))
        self.assertFalse(gitlab.is_mr_pipeline(object()))

    def test_gives_up_and_says_so(self):
        """Test that a pipeline which stays empty is reported, not hidden

        It is triggered only once, however many times it is looked at.
        """
        project, merge_req = self._project([('skipped', 0)] * 12)
        ret, err = self._run(project)
        self.assertFalse(ret)
        merge_req.pipelines.create.assert_called_once()
        self.assertIn('check it by hand', err)

    def test_not_available(self):
        """Test that a missing gitlab module is handled"""
        with mock.patch.object(gitlab, 'check_available',
                               return_value=False):
            with terminal.capture():
                self.assertFalse(gitlab.ensure_mr_pipeline('ci', 42))


class TestNarrowPipelines(unittest.TestCase):
    """Tests for working out which pipeline a merge request needs"""

    def setUp(self):
        """Set up a database"""
        fd, self.db_path = tempfile.mkstemp(suffix='.db')
        os.close(fd)
        os.unlink(self.db_path)
        with terminal.capture():
            self.dbs = database.Database(self.db_path)
            self.dbs.start()

    def tearDown(self):
        """Clean up the database"""
        self.dbs.close()
        os.unlink(self.db_path)
        database.Database.instances.clear()

    @staticmethod
    def _mr(pipeline_id=100, status='failed', sha='bbb'):
        """Build a merge request"""
        return gitlab.PickmanMr(
            iid=1, title='[pickman] Test', web_url='https://gitlab.com/mr/1',
            source_branch='cherry-test', description='Test',
            pipeline_status=status, pipeline_id=pipeline_id, sha=sha)

    @staticmethod
    def _git(changed='', head='bbb'):
        """Make a run_git() which reports the given changes

        Args:
            changed (str): Output of 'git diff --name-only', or None to fail
            head (str): Output of 'git rev-parse HEAD'
        """
        def run(args):
            if args[0] == 'diff':
                if changed is None:
                    raise command.CommandExc('bad revision', None)
                return changed
            if args[0] == 'rev-parse':
                return head
            return ''
        return run

    # Results of the full pipeline 100 on commit aaa. A job which needs a
    # manual one is skipped
    BASE = gitlab.PipelineJobs('aaa', 'failed', {
        'sandbox': 'success', 'rpi3': 'failed', 'samus': 'failed',
        'snow': 'canceled', 'manual-job': 'manual',
        'manual-job (variant)': 'skipped'})

    def test_jobs_affected(self):
        """Test working out whether a new commit can affect any job"""
        # Only files which no job reads, or no change at all
        for changed in ('.pickman-history\n', ''):
            with mock.patch.object(control, 'run_git',
                                   side_effect=self._git(changed)):
                self.assertFalse(control.jobs_affected('aaa', 'bbb'))

        # Anything else, or a diff which fails, can affect them
        with mock.patch.object(control, 'run_git', side_effect=self._git(
                '.pickman-history\nboard/foo.c\n')):
            self.assertTrue(control.jobs_affected('aaa', 'bbb'))
        with mock.patch.object(control, 'run_git',
                               side_effect=self._git(None)):
            self.assertTrue(control.jobs_affected('aaa', 'bbb'))

    def test_job_view(self):
        """Test combining the results of several pipelines"""
        pipes = {
            100: self.BASE,
            101: gitlab.PipelineJobs('bbb', 'failed', {
                'rpi3': 'success', 'samus': 'failed', 'snow': 'failed'}),
            102: gitlab.PipelineJobs('ccc', 'failed', {
                'samus': 'failed', 'snow': 'success'}),
        }
        get = mock.Mock(side_effect=lambda _, pid: pipes.get(pid))
        with mock.patch.object(gitlab, 'get_pipeline_jobs', get):
            # The head pipeline is a full one
            self.assertEqual((100, 'aaa', self.BASE.jobs),
                             control._job_view('ci', self._mr(), self.dbs))

            # The current pipeline is pickman's, carrying over from 100
            self.dbs.cirun_add(1, 101, 'bbb', 100, ['rpi3', 'samus', 'snow'])
            self.dbs.cirun_add(1, 102, 'ccc', 100, ['samus', 'snow'])
            self.assertEqual(
                (100, 'aaa', {'sandbox': 'success', 'rpi3': 'success',
                              'samus': 'failed', 'snow': 'success',
                              'manual-job': 'manual',
                              'manual-job (variant)': 'skipped'}),
                control._job_view('ci', self._mr(102), self.dbs))

            # A pipeline which cannot be read
            del pipes[101]
            self.assertIsNone(control._job_view('ci', self._mr(102),
                                                self.dbs))
            del pipes[100]
            self.assertIsNone(control._job_view('ci', self._mr(), self.dbs))

    def _push_with_ci(self, changed):
        """Run _push_with_ci() with pipeline 100 as the merge request's

        Args:
            changed (str): Output of 'git diff --name-only' since pipeline 100

        Returns:
            tuple: (note, push mock)
        """
        with mock.patch.object(control, 'run_git',
                               side_effect=self._git(changed)), \
             mock.patch.object(gitlab, 'get_pipeline_jobs',
                               return_value=self.BASE), \
             mock.patch.object(gitlab, 'push_branch') as push:
            with terminal.capture():
                note = control._push_with_ci('ci', self._mr(), self.dbs)
        return note, push

    def test_push_with_ci_skip(self):
        """Test that a change which no job reads runs no pipeline"""
        for changed in ('.pickman-history', ''):
            note, push = self._push_with_ci(changed)
            push.assert_called_once_with('ci', 'cherry-test', force=True)
            self.assertIn('No pipeline is needed: nothing which the jobs read '
                          'has changed since pipeline 100 (commit aaa), so '
                          'its results stand. Still failing: rpi3, samus, '
                          'snow.', note)
        self.assertIsNone(self.dbs.cirun_latest(1))

        # Without failures, there is nothing more to say
        passed = gitlab.PipelineJobs('aaa', 'success', {'rpi3': 'success'})
        with mock.patch.object(control, 'run_git',
                               side_effect=self._git('')), \
             mock.patch.object(gitlab, 'get_pipeline_jobs',
                               return_value=passed), \
             mock.patch.object(gitlab, 'push_branch'):
            with terminal.capture():
                note = control._push_with_ci(
                    'ci', self._mr(status='success'), self.dbs)
        self.assertTrue(note.endswith('so its results stand.'))

    def _review_after_failure(self, fix):
        """Push a review which changes only the history, after a failure

        The push runs no pipeline. The failure before it still counts, so
        it is not fixed again, and a rebase sees it as dealt with rather
        than waiting for a fix.

        Args:
            fix (str): How the pipeline fix handled failed pipeline 100

        Returns:
            str: Why the pipeline is good, from _last_pipeline(), or None
        """
        self.dbs.pfix_add(1, 100, 1, fix)
        self.dbs.commit()
        with mock.patch.object(control, 'run_git',
                               side_effect=self._git('.pickman-history')), \
             mock.patch.object(gitlab, 'get_pipeline_jobs',
                               return_value=self.BASE), \
             mock.patch.object(gitlab, 'push_branch') as push:
            with terminal.capture():
                note = control._push_review('ci', self._mr(), self.dbs,
                                            'master', False)
        push.assert_called_once_with('ci', 'cherry-test', force=True)
        self.assertIn('No pipeline is needed', note)

        # The head pipeline is now a skipped one, on a new commit
        count = self.dbs.pfix_count(1)
        after = self._mr(pipeline_id=101, status='skipped', sha='ccc')
        with mock.patch.object(control, 'run_git'), \
             mock.patch.object(gitlab, 'get_last_pipeline',
                               return_value=(100, 'failed')), \
             mock.patch.object(gitlab, 'get_failed_jobs') as failed, \
             mock.patch.object(agent, 'fix_pipeline') as agent_fix:
            with terminal.capture():
                self.assertEqual(0, control.process_pipeline_failures(
                    'ci', [after], self.dbs, 'master', 3))
            last = control._last_pipeline('ci', after, self.dbs)
        failed.assert_not_called()
        agent_fix.assert_not_called()
        self.assertEqual(count, self.dbs.pfix_count(1))
        self.assertEqual((100, 'failed', fix), last[:3])
        return last[3]

    def test_review_after_failure(self):
        """Test a review push after a failure which the fix looked at"""
        self.assertIsNone(self._review_after_failure('failure'))

    def test_review_after_shared_failure(self):
        """Test a review push after a failure not down to the series"""
        self.assertIn('fail in other merge requests too',
                      self._review_after_failure('shared'))

    def test_push_with_ci_full(self):
        """Test that a fix which changes code runs every job"""
        note, push = self._push_with_ci('board/foo.c')
        push.assert_called_once_with('ci', 'cherry-test', force=True,
                                     skip_ci=False)
        self.assertEqual('', note)

        # Likewise if the pipeline cannot be read
        with mock.patch.object(gitlab, 'get_pipeline_jobs',
                               return_value=None), \
             mock.patch.object(gitlab, 'push_branch') as push:
            self.assertEqual('', control._push_with_ci('ci', self._mr(),
                                                       self.dbs))
        push.assert_called_once_with('ci', 'cherry-test', force=True,
                                     skip_ci=False)

        # ...or if it has not finished, so its results are not known. It is
        # for an older version, so it is cancelled
        with mock.patch.object(gitlab, 'get_pipeline_jobs') as get, \
             mock.patch.object(gitlab, 'get_busy_pipelines',
                               return_value=[100]), \
             mock.patch.object(gitlab, 'cancel_pipeline',
                               return_value=True) as cancel, \
             mock.patch.object(gitlab, 'push_branch') as push:
            with terminal.capture():
                self.assertEqual('', control._push_with_ci(
                    'ci', self._mr(status='running'), self.dbs))
        get.assert_not_called()
        push.assert_called_once_with('ci', 'cherry-test', force=True,
                                     skip_ci=False)
        cancel.assert_called_once_with('ci', 100)

    def test_push_new_version(self):
        """Test cancelling the pipelines for an older version"""
        calls = mock.Mock()
        calls.busy.return_value = [98, 100]
        calls.cancel.side_effect = [False, True]
        with mock.patch.object(gitlab, 'get_busy_pipelines', calls.busy), \
             mock.patch.object(gitlab, 'push_branch', calls.push), \
             mock.patch.object(gitlab, 'cancel_pipeline', calls.cancel):
            tout.init(tout.INFO)
            try:
                with terminal.capture() as (out, _):
                    control._push_new_version('ci', 1, 'cherry-test')
            finally:
                tout.init(tout.WARNING)

        # The list comes before the push, so it cannot hold the new pipeline
        self.assertEqual([
            mock.call.busy('ci', 1, control.PIPELINE_BUSY),
            mock.call.push('ci', 'cherry-test', force=True, skip_ci=False),
            mock.call.cancel('ci', 98),
            mock.call.cancel('ci', 100),
        ], calls.mock_calls)
        self.assertEqual(
            'MR !1: cancelled pipeline 100, which is for an older version\n',
            out.getvalue())

        # If the push fails, the old pipelines still test the branch
        with mock.patch.object(gitlab, 'get_busy_pipelines',
                               return_value=[100]), \
             mock.patch.object(gitlab, 'push_branch',
                               side_effect=command.CommandExc('no', None)), \
             mock.patch.object(gitlab, 'cancel_pipeline') as cancel:
            with self.assertRaises(command.CommandExc):
                control._push_new_version('ci', 1, 'cherry-test')
        cancel.assert_not_called()

    def test_current_pipeline(self):
        """Test putting pickman's pipeline in place of the head pipeline"""
        mr = self._mr(pipeline_id=98)
        get = mock.Mock(return_value=gitlab.PipelineJobs('bbb', 'running',
                                                         {}))
        with mock.patch.object(gitlab, 'get_pipeline_jobs', get):
            # No commit known, or no pipeline of pickman's
            self.assertEqual((mr._replace(sha=None), None),
                             control._current_pipeline(
                                 'ci', mr._replace(sha=None), self.dbs))
            self.assertEqual((mr, None),
                             control._current_pipeline('ci', mr, self.dbs))

            self.dbs.cirun_add(1, 99, 'bbb', 90, ['rpi3'])
            new_mr, run = control._current_pipeline('ci', mr, self.dbs)
            self.assertEqual(99, run.pipeline_id)
            self.assertEqual((99, 'running'),
                             (new_mr.pipeline_id, new_mr.pipeline_status))

            # Not for the merge request's commit, or older than its head
            self.assertEqual((mr._replace(sha='ccc'), None),
                             control._current_pipeline(
                                 'ci', mr._replace(sha='ccc'), self.dbs))
            newer = mr._replace(pipeline_id=120)
            self.assertEqual((newer, None),
                             control._current_pipeline('ci', newer,
                                                       self.dbs))

            # A pipeline which cannot be read has no status
            get.return_value = None
            new_mr, _ = control._current_pipeline('ci', mr, self.dbs)
            self.assertIsNone(new_mr.pipeline_status)

    def test_current_pipeline_skipped(self):
        """Test looking past a skipped head pipeline, from a ci.skip push"""
        mr = self._mr(pipeline_id=120, status='skipped', sha='ccc')
        with mock.patch.object(gitlab, 'get_last_pipeline',
                               return_value=None) as last:
            # Nothing has run
            self.assertEqual((mr, None),
                             control._current_pipeline('ci', mr, self.dbs))
            last.assert_called_once_with('ci', 1)

            # The pipeline from before the push, though for another commit
            last.return_value = (100, 'failed')
            self.assertEqual(
                (mr._replace(pipeline_id=100, pipeline_status='failed'),
                 None),
                control._current_pipeline('ci', mr, self.dbs))

            # Likewise one of pickman's, e.g. from the push which started it
            self.dbs.cirun_add(1, 101, 'bbb', 100, ['rpi3'])
            last.return_value = (101, 'success')
            new_mr, run = control._current_pipeline('ci', mr, self.dbs)
            self.assertEqual(101, run.pipeline_id)
            self.assertEqual((101, 'success'),
                             (new_mr.pipeline_id, new_mr.pipeline_status))

    def test_run_passed_reported_once(self):
        """Test that a passing pipeline of pickman's is reported, once"""
        self.dbs.cirun_add(1, 101, 'bbb', 100, ['rpi3', 'samus', 'snow'])
        pipes = {
            100: self.BASE,
            101: gitlab.PipelineJobs('bbb', 'success', {
                'rpi3': 'success', 'snow': 'success'}),
        }
        with mock.patch.object(control, 'run_git'), \
             mock.patch.object(gitlab, 'get_pipeline_jobs',
                               side_effect=lambda _, pid: pipes.get(pid)), \
             mock.patch.object(gitlab, 'get_last_pipeline',
                               return_value=(101, 'success')), \
             mock.patch.object(gitlab, 'reply_to_mr') as reply:
            with terminal.capture():
                for _ in range(2):
                    self.assertEqual(0, control.process_pipeline_failures(
                        'ci', [self._mr(98, 'skipped')], self.dbs,
                        'master', 3))
        reply.assert_called_once()
        msg = reply.call_args[0][2]
        self.assertIn('Pipeline 101 passed, running only: rpi3, samus, snow',
                      msg)
        self.assertIn('The other jobs passed in pipeline 100', msg)
        self.assertIn('Still failing, as in other merge requests: samus', msg)
        self.assertTrue(self.dbs.cirun_latest(1).reported)

        # Without the results, just the pipeline is reported
        with mock.patch.object(gitlab, 'get_pipeline_jobs',
                               return_value=None), \
             mock.patch.object(gitlab, 'reply_to_mr') as reply:
            with terminal.capture():
                control._report_run_passed(
                    'ci', self._mr(), self.dbs.cirun_latest(1), self.dbs)
        self.assertNotIn('Still failing', reply.call_args[0][2])

    def _run_failed(self, head_id, run=True):
        """Check that a failing pipeline 101 goes to the agent

        Args:
            head_id (int): ID of the merge request's head pipeline, which is
                skipped
            run (bool): True if pipeline 101 is pickman's own
        """
        if run:
            self.dbs.cirun_add(1, 101, 'bbb', 100, ['rpi3'])
        failed = [gitlab.FailedJob(id=5, name='rpi3', stage='test',
                                   web_url='u', log_tail='err')]
        with mock.patch.object(control, 'run_git'), \
             mock.patch.object(gitlab, 'get_pipeline_jobs',
                               return_value=gitlab.PipelineJobs(
                                   'bbb', 'failed', {'rpi3': 'failed'})), \
             mock.patch.object(gitlab, 'get_last_pipeline',
                               return_value=(101, 'failed')), \
             mock.patch.object(gitlab, 'get_failed_jobs',
                               return_value=failed) as get_failed, \
             mock.patch.object(gitlab, 'get_shared_failures',
                               return_value={}), \
             mock.patch.object(agent, 'fix_pipeline',
                               return_value=(False, 'No luck')), \
             mock.patch.object(gitlab, 'reply_to_mr'):
            with terminal.capture():
                self.assertEqual(1, control.process_pipeline_failures(
                    'ci', [self._mr(head_id, 'skipped')], self.dbs, 'master',
                    3))
        get_failed.assert_called_once_with('ci', 101)
        self.assertTrue(self.dbs.pfix_has(1, 101))

    def test_run_failed_is_fixed(self):
        """Test that a failing pipeline of pickman's goes to the agent"""
        self._run_failed(98)

    def test_run_failed_skipped_head(self):
        """Test a failing pipeline of pickman's with a newer skipped head

        The push which starts pickman's pipeline makes a skipped one too,
        which can have a higher ID. If that hides the failure, the fix never
        runs and a rebase waits for it for ever.
        """
        self._run_failed(102)

    def test_failed_before_skipped_push(self):
        """Test a failing pipeline from before a push with ci.skip

        A push for review comments which change nothing the jobs read runs
        no pipeline. The failure before it still has to be fixed, or else
        a rebase waits for the fix for ever.
        """
        self._run_failed(102, run=False)


class TestGetMrComments(unittest.TestCase):
    """Tests for reading the review comments on a merge request"""

    def test_own_notes_skipped(self):
        """Test that system notes and pickman's own notes are left out"""
        def note(note_id, user_id, system=False):
            return mock.Mock(id=note_id, system=system, body=f'note {note_id}',
                             author={'id': user_id, 'username': f'u{user_id}'},
                             created_at='2026-11-02', resolvable=True,
                             resolved=False)

        glab = mock.Mock()
        glab.user.id = 7
        project = glab.projects.get.return_value
        project.mergerequests.get.return_value.notes.list.return_value = [
            note(1, 3), note(2, 7), note(3, 3, system=True), note(4, 5)]
        with mock.patch.object(gitlab, 'check_available',
                               return_value=True), \
             mock.patch.object(gitlab, 'get_token', return_value='tok'), \
             mock.patch.object(gitlab, 'get_remote_url',
                               return_value=TEST_SSH_URL), \
             mock.patch('gitlab.Gitlab', return_value=glab):
            comments = gitlab.get_mr_comments('ci', 42)
        glab.auth.assert_called_once()
        self.assertEqual([(1, 'u3'), (4, 'u5')],
                         [(c.id, c.author) for c in comments])


class TestGetSharedFailures(unittest.TestCase):
    """Tests for finding jobs which fail in other merge requests too"""

    @staticmethod
    def _pipe(mr_iid, status, failed=()):
        """Build a mock merge-request pipeline

        Args:
            mr_iid (int): Merge request it belongs to, or None for a branch
            status (str): Pipeline status
            failed (tuple of str): Names of the jobs which failed in it

        Return:
            Mock: pipeline
        """
        ref = (f'refs/merge-requests/{mr_iid}/head' if mr_iid
               else 'master')
        pipe = mock.Mock(ref=ref, status=status)
        jobs = []
        for name in failed:
            job = mock.Mock()
            job.name = name
            jobs.append(job)
        pipe.jobs.list.return_value = jobs
        return pipe

    def _run(self, pipes, names, **kwargs):
        """Run get_shared_failures() against some pipelines, newest first

        Return:
            tuple: (result, project mock)
        """
        project = mock.Mock()
        project.pipelines.list.return_value = pipes
        glab = mock.Mock()
        glab.projects.get.return_value = project
        with mock.patch.object(gitlab, 'check_available',
                               return_value=True), \
             mock.patch.object(gitlab, 'get_token', return_value='tok'), \
             mock.patch.object(gitlab, 'get_remote_url',
                               return_value=TEST_SSH_URL), \
             mock.patch('gitlab.Gitlab', return_value=glab):
            with terminal.capture():
                result = gitlab.get_shared_failures('ci', 42, names,
                                                    **kwargs)
        return result, project

    def test_shared(self):
        """Test that only each other MR's newest finished pipeline counts"""
        pipes = [
            self._pipe(42, 'failed', ['samus', 'rpi3']),
            self._pipe(10, 'running'),
            self._pipe(10, 'failed', ['samus', 'snow']),
            self._pipe(10, 'failed', ['rpi3']),
            self._pipe(None, 'failed', ['rpi3']),
            self._pipe(11, 'failed', ['samus', 'other']),
            self._pipe(12, 'success'),
            self._pipe(12, 'failed', ['snow', 'rpi3']),
        ]
        result, project = self._run(pipes, ['samus', 'snow', 'rpi3'])
        self.assertEqual({'samus': [10, 11]}, result)
        kwargs = project.pipelines.list.call_args[1]
        self.assertEqual('merge_request_event', kwargs['source'])
        self.assertIn('updated_after', kwargs)

        # Asking for fewer merge requests lets snow through
        result, _ = self._run(pipes, ['samus', 'snow', 'rpi3'], min_mrs=1)
        self.assertEqual({'samus': [10, 11], 'snow': [10]}, result)

    def test_nothing_to_check(self):
        """Test that no failed jobs needs no API calls"""
        with mock.patch.object(gitlab, 'check_available') as check:
            self.assertEqual({}, gitlab.get_shared_failures('ci', 42, []))
        check.assert_not_called()

    def test_unavailable(self):
        """Test that a missing module, token or URL reports nothing shared"""
        with mock.patch.object(gitlab, 'check_available',
                               return_value=False):
            self.assertEqual({}, gitlab.get_shared_failures('ci', 42, ['a']))
        with mock.patch.object(gitlab, 'check_available',
                               return_value=True), \
             mock.patch.object(gitlab, 'get_token', return_value=None):
            self.assertEqual({}, gitlab.get_shared_failures('ci', 42, ['a']))
        with mock.patch.object(gitlab, 'check_available',
                               return_value=True), \
             mock.patch.object(gitlab, 'get_token', return_value='tok'), \
             mock.patch.object(gitlab, 'get_remote_url',
                               return_value='not-a-url'):
            self.assertEqual({}, gitlab.get_shared_failures('ci', 42, ['a']))

    def test_api_error(self):
        """Test that an API error reports nothing shared, with a warning"""
        project = mock.Mock()
        project.pipelines.list.side_effect = \
            gitlab.gitlab.exceptions.GitlabError('denied')
        glab = mock.Mock()
        glab.projects.get.return_value = project
        with mock.patch.object(gitlab, 'check_available',
                               return_value=True), \
             mock.patch.object(gitlab, 'get_token', return_value='tok'), \
             mock.patch.object(gitlab, 'get_remote_url',
                               return_value=TEST_SSH_URL), \
             mock.patch('gitlab.Gitlab', return_value=glab):
            with terminal.capture() as (_, err):
                result = gitlab.get_shared_failures('ci', 42, ['a'])
        self.assertEqual({}, result)
        self.assertIn('Could not check other pipelines: denied',
                      err.getvalue())

    def test_mr_iid_of_ref(self):
        """Test reading the merge request from a pipeline ref"""
        self.assertEqual(42, gitlab.mr_iid_of_ref(
            'refs/merge-requests/42/head'))
        self.assertIsNone(gitlab.mr_iid_of_ref('cherry-abc'))
        self.assertIsNone(gitlab.mr_iid_of_ref(None))


class TestPipelineApi(unittest.TestCase):
    """Tests for reading pipelines and their jobs"""

    @staticmethod
    def _job(name, status):
        """Build a mock job"""
        job = mock.Mock(status=status)
        job.name = name
        return job

    def test_connect_timeout(self):
        """Test that a server which never answers does not block forever"""
        with socket.socket() as srv:
            # Take the connection but never answer it
            srv.bind(('127.0.0.1', 0))
            srv.listen(1)
            host = f'127.0.0.1:{srv.getsockname()[1]}'
            with mock.patch.object(gitlab, 'TIMEOUT', 0.1):
                glab = gitlab.connect(host, 'tok')

                # Without a timeout, the request below would never return
                self.assertEqual(0.1, glab.timeout)
                with self.assertRaises(requests.exceptions.Timeout):
                    glab.projects.get('group/project')

    def test_get_project(self):
        """Test that a missing module, token or URL gives no project"""
        with mock.patch.object(gitlab, 'check_available',
                               return_value=False):
            self.assertIsNone(gitlab.get_project('ci'))
        with mock.patch.object(gitlab, 'check_available',
                               return_value=True), \
             mock.patch.object(gitlab, 'get_token', return_value=None):
            self.assertIsNone(gitlab.get_project('ci'))
        with mock.patch.object(gitlab, 'check_available',
                               return_value=True), \
             mock.patch.object(gitlab, 'get_token', return_value='tok'), \
             mock.patch.object(gitlab, 'get_remote_url',
                               return_value='not-a-url'):
            self.assertIsNone(gitlab.get_project('ci'))

        glab = mock.Mock()
        with mock.patch.object(gitlab, 'check_available',
                               return_value=True), \
             mock.patch.object(gitlab, 'get_token', return_value='tok'), \
             mock.patch.object(gitlab, 'get_remote_url',
                               return_value=TEST_SSH_URL), \
             mock.patch('gitlab.Gitlab', return_value=glab) as mock_glab:
            project = gitlab.get_project('ci')
        self.assertIs(glab.projects.get.return_value, project)
        mock_glab.assert_called_once_with('https://gitlab.com',
                                          private_token='tok',
                                          timeout=gitlab.TIMEOUT)
        glab.projects.get.assert_called_once_with('group/project')

    def test_get_pipeline_jobs(self):
        """Test reading the jobs in a pipeline"""
        project = mock.Mock()
        pipeline = project.pipelines.get.return_value
        pipeline.sha = 'abc'
        pipeline.status = 'failed'
        pipeline.jobs.list.return_value = [self._job('rpi3', 'success'),
                                           self._job('samus', 'failed')]
        with mock.patch.object(gitlab, 'get_project', return_value=project):
            result = gitlab.get_pipeline_jobs('ci', 7)
        self.assertEqual(gitlab.PipelineJobs(
            'abc', 'failed', {'rpi3': 'success', 'samus': 'failed'}), result)
        project.pipelines.get.assert_called_once_with(7)

        with mock.patch.object(gitlab, 'get_project', return_value=None):
            self.assertIsNone(gitlab.get_pipeline_jobs('ci', 7))

        project.pipelines.get.side_effect = \
            gitlab.gitlab.exceptions.GitlabError('gone')
        with mock.patch.object(gitlab, 'get_project', return_value=project):
            with terminal.capture() as (_, err):
                self.assertIsNone(gitlab.get_pipeline_jobs('ci', 7))
        self.assertIn('Could not read pipeline 7: gone', err.getvalue())

    def test_get_busy_pipelines(self):
        """Test finding the pipelines which have yet to finish"""
        project = mock.Mock()
        mr_pipes = project.mergerequests.get.return_value.pipelines
        mr_pipes.list.return_value = [
            mock.Mock(id=9, status='running'),
            mock.Mock(id=8, status='success'),
            mock.Mock(id=7, status='pending'),
            mock.Mock(id=6, status='skipped')]
        with mock.patch.object(gitlab, 'get_project', return_value=project):
            self.assertEqual([7, 9], gitlab.get_busy_pipelines(
                'ci', 5, ('pending', 'running')))
        project.mergerequests.get.assert_called_once_with(5)

        with mock.patch.object(gitlab, 'get_project', return_value=None):
            self.assertEqual([], gitlab.get_busy_pipelines(
                'ci', 5, ('running',)))

        mr_pipes.list.side_effect = gitlab.gitlab.exceptions.GitlabError(
            'gone')
        with mock.patch.object(gitlab, 'get_project', return_value=project):
            with terminal.capture() as (_, err):
                self.assertEqual([], gitlab.get_busy_pipelines(
                    'ci', 5, ('running',)))
        self.assertIn('MR !5: could not read its pipelines: gone',
                      err.getvalue())

    def test_cancel_pipeline(self):
        """Test cancelling a pipeline"""
        project = mock.Mock()
        with mock.patch.object(gitlab, 'get_project', return_value=project):
            self.assertTrue(gitlab.cancel_pipeline('ci', 7))
        project.pipelines.get.assert_called_once_with(7, lazy=True)
        project.pipelines.get.return_value.cancel.assert_called_once_with()

        with mock.patch.object(gitlab, 'get_project', return_value=None):
            self.assertFalse(gitlab.cancel_pipeline('ci', 7))

        project.pipelines.get.return_value.cancel.side_effect = \
            gitlab.gitlab.exceptions.GitlabError('done')
        with mock.patch.object(gitlab, 'get_project', return_value=project):
            with terminal.capture() as (_, err):
                self.assertFalse(gitlab.cancel_pipeline('ci', 7))
        self.assertIn('Could not cancel pipeline 7: done', err.getvalue())

class TestRemovedIdentifiers(unittest.TestCase):
    """Tests for finding names a revert would take away"""

    @staticmethod
    def _hunk(*lines):
        """Build a hunk from some diff lines"""
        return drift.parse_diff('\n'.join(
            ['diff --git a/f.h b/f.h', '--- a/f.h', '+++ b/f.h',
             '@@ -1,1 +1,%d @@' % (len(lines) + 1), ' ctx'] +
            list(lines) + [''])).pop().hunks[0]

    def test_define(self):
        """Test that a macro a revert would remove is found"""
        hunk = self._hunk('+#define SANDBOX_SPL_FIT_ADDR\t0x4000000')
        self.assertIn('SANDBOX_SPL_FIT_ADDR',
                      drift.removed_identifiers([hunk]))

    def test_comment_ignored(self):
        """Test that a name merely mentioned in a comment is not counted

        Prose names things which live elsewhere, so counting them would
        blame the wrong file for holding a hunk back.
        """
        hunk = self._hunk('+ * see CONFIG_SYS_LOAD_ADDR for the other one',
                          '+#define SANDBOX_SPL_FIT_ADDR\t0x4000000')
        names = drift.removed_identifiers([hunk])
        self.assertIn('SANDBOX_SPL_FIT_ADDR', names)
        self.assertNotIn('CONFIG_SYS_LOAD_ADDR', names)

    def test_use_is_not_a_definition(self):
        """Test that a name a hunk only uses is not collected

        Most of a hunk is uses - a linker keyword, a binding constant - and
        removing a use cannot break anything else.
        """
        hunk = self._hunk('+\t.bss (NOLOAD_SECTION) : {')
        self.assertEqual(drift.removed_identifiers([hunk]), set())

    def test_lds_assignment_is_a_definition(self):
        """Test that a linker script assignment defines its name"""
        self.assertIn('__rel_dyn_end',
                      drift.defined_names('\t__rel_dyn_end = .;', 'a.lds'))
        # ...but the same shape in C is an assignment, not a definition
        self.assertEqual(drift.defined_names('\t__rel_dyn_end = .;', 'a.c'),
                         set())

    def test_kconfig_symbol_is_a_definition(self):
        """Test that a config symbol is defined, but its help text is not"""
        self.assertIn(
            'SEC_FIRMWARE_ARMV8',
            drift.defined_names('config SEC_FIRMWARE_ARMV8', 'Kconfig'))
        self.assertEqual(
            drift.defined_names('\t  set the bootm_boot_mode env', 'Kconfig'),
            set())

    def test_dts_label_is_a_definition(self):
        """Test that a device-tree label defines its name"""
        self.assertIn('cp0_smi_pins',
                      drift.defined_names('\tcp0_smi_pins: cp0-smi-pins {',
                                          'a.dtsi'))
        # A property which merely uses a binding constant does not
        self.assertEqual(
            drift.defined_names('\tgpios = <&gpio 1 GPIO_ACTIVE_LOW>;',
                                'a.dtsi'), set())

    def test_skipped_words_ignored(self):
        """Test that a common word is not collected even where it defines"""
        hunk = self._hunk('+#define include 1')
        self.assertEqual(drift.removed_identifiers([hunk]), set())

    def test_call_is_not_a_definition(self):
        """Test that a call in a return statement is not taken as a definition

        'return foo(x);' matches the shape of a function definition if the
        leading keyword is read as a return type, which declined files for
        names they only call.
        """
        for text in ('\treturn fdtdec_setup_memory_banksize();',
                     '\treturn bloblist_reloc((void *)addr, size);',
                     '\tif (some_long_helper(x))'):
            self.assertEqual(drift.defined_names(text, 'a.c'), set(), text)
        # A real definition is still found
        self.assertIn('sandbox_do_thing',
                      drift.defined_names(
                          'static int sandbox_do_thing(struct udevice *dev)',
                          'a.c'))

    def test_short_names_ignored(self):
        """Test that a short common word is not counted

        'clk' appears all over the tree, so treating it as a definition
        would decline every hunk.
        """
        hunk = self._hunk('+\tstruct clk clk;')
        self.assertEqual(drift.removed_identifiers([hunk]), set())

    def test_removed_lines_ignored(self):
        """Test that lines the hunk removes are not counted

        A revert puts those back, so they cannot go missing.
        """
        hunk = self._hunk('-#define SOME_OLD_NAME 1')
        self.assertEqual(drift.removed_identifiers([hunk]), set())


class TestDriftMasking(unittest.TestCase):
    """Tests for telling code apart from strings and comments"""

    def test_block_comment_line(self):
        """Test that a line continuing a block comment is all comment"""
        text = ' * see SOME_LONG_NAME for details'
        self.assertEqual(drift.masked_positions(text),
                         set(range(len(text))))
        self.assertFalse(drift.is_code_reference(text, 'SOME_LONG_NAME'))

    def test_string_literal(self):
        """Test that a name inside a string is not a reference

        U-Boot names environment variables and commands in quotes all over
        the tree, and reverting a definition cannot break a quoted word.
        """
        text = '\tchar *s = env_get("bootm_boot_mode");'
        self.assertFalse(drift.is_code_reference(text, 'bootm_boot_mode'))

    def test_single_quotes(self):
        """Test that a single-quoted section is masked too"""
        text = "\tc = 'SOME_LONG_NAME';"
        self.assertFalse(drift.is_code_reference(text, 'SOME_LONG_NAME'))

    def test_escape_inside_string(self):
        """Test that an escaped quote does not end the string early"""
        text = '\tputs("a\\"b SOME_LONG_NAME");'
        self.assertFalse(drift.is_code_reference(text, 'SOME_LONG_NAME'))

    def test_trailing_line_comment(self):
        """Test that a name after // is not a reference"""
        text = '\tx = 1;  // SOME_LONG_NAME'
        self.assertFalse(drift.is_code_reference(text, 'SOME_LONG_NAME'))

    def test_trailing_block_comment(self):
        """Test that a name after /* is not a reference"""
        text = '\tx = 1;  /* SOME_LONG_NAME */'
        self.assertFalse(drift.is_code_reference(text, 'SOME_LONG_NAME'))

    def test_real_code_reference(self):
        """Test that a name used as code is a reference"""
        text = '\theader = map_sysmem(SANDBOX_SPL_FIT_ADDR, size);'
        self.assertTrue(drift.is_code_reference(text, 'SANDBOX_SPL_FIT_ADDR'))

    def test_code_before_a_string(self):
        """Test that code is still seen when a string follows it"""
        text = '\tif (SOME_LONG_NAME) puts("SOME_LONG_NAME");'
        self.assertTrue(drift.is_code_reference(text, 'SOME_LONG_NAME'))

    def test_name_absent(self):
        """Test that a line without the name is not a reference"""
        self.assertFalse(drift.is_code_reference('\tx = 1;', 'NO_SUCH_NAME'))


class TestDriftLoadBearing(unittest.TestCase):
    """Tests for declining a revert which would break something"""

    def tearDown(self):
        """Clean up test fixtures"""
        command.TEST_RESULT = None

    @staticmethod
    def _info(path, added_lines):
        """Build a DriftInfo whose one file adds a distinctive name

        Args:
            path (str): File the hunk is in
            added_lines (list of int): Downstream lines the hunk adds
        """
        hunk = drift.Hunk(path, 1, 2, added_lines,
                          ['@@ -1,1 +1,2 @@', '+#define SOME_LONG_NAME 1'],
                          'abc123')
        return control.DriftInfo(
            'a' * 40, [], {path: [drift.Verdict(hunk, drift.DRIFT, None)]},
            [], set(), set(), 0, [], [])

    def _grep(self, hits):
        """Answer git grep with some hits

        Args:
            hits (list of tuple): (path, line number) each using the name
        """
        out = ''.join(f'ci/master:{path}:{num}:  SOME_LONG_NAME\n'
                      for path, num in hits)

        def handle(**_):
            return command.CommandResult(stdout=out)

        command.TEST_RESULT = handle

    def test_user_outside_the_set(self):
        """Test that a user outside the revert is declined"""
        info = self._info('a.h', [1])
        self._grep([('b.c', 40)])
        with terminal.capture():
            held = control.drift_load_bearing(info, ['a.h'], 'ci/master')
        self.assertEqual(held,
                         {'a.h': [('SOME_LONG_NAME', 'b.c',
                                   'removes')]})

    def test_user_inside_the_set_still_counts(self):
        """Test that a user being reverted for another hunk still counts

        Being in the revert does not mean the use goes away: the file may be
        reverted for something else and keep using the name.
        """
        info = self._info('a.h', [1])
        # b.c is reverted, but its line 40 is not one the revert removes
        info.verdicts['b.c'] = []
        self._grep([('b.c', 40)])
        with terminal.capture():
            held = control.drift_load_bearing(info, ['a.h', 'b.c'],
                                              'ci/master')
        self.assertEqual(held,
                         {'a.h': [('SOME_LONG_NAME', 'b.c',
                                   'removes')]})

    def test_use_removed_by_the_revert(self):
        """Test that a use which the revert itself takes away is ignored"""
        info = self._info('a.h', [1])
        hunk = drift.Hunk('b.c', 40, 1, [40], ['@@ -40 +40 @@',
                                               '+  SOME_LONG_NAME'], 'd')
        info.verdicts['b.c'] = [drift.Verdict(hunk, drift.DRIFT, None)]
        self._grep([('b.c', 40)])
        with terminal.capture():
            held = control.drift_load_bearing(info, ['a.h', 'b.c'],
                                              'ci/master')
        self.assertEqual(held, {})

    def test_survives_revert_false(self):
        """Test that a name only added is reported as removed, not changed"""
        hunk = drift.Hunk('a.h', 1, 2, [1],
                          ['@@ -1,1 +1,2 @@', '+#define SOME_LONG_NAME 1'],
                          'abc123')
        self.assertFalse(drift.survives_revert([hunk], 'SOME_LONG_NAME'))

    def test_says_changes_when_the_name_survives(self):
        """Test that a name on both sides is reported as changed, not removed

        A revert which restores an older prototype leaves the name in place;
        what breaks is every caller of the newer one, so calling it a removal
        sends the reader looking for the wrong thing.
        """
        hunk = drift.Hunk('a.h', 1, 2, [1],
                          ['@@ -1,1 +1,2 @@',
                           '-int SOME_LONG_NAME(void *blob);',
                           '+int SOME_LONG_NAME(void *blob, int extra);'],
                          'abc123')
        info = control.DriftInfo(
            'a' * 40, [], {'a.h': [drift.Verdict(hunk, drift.DRIFT, None)]},
            [], set(), set(), 0, [], [])
        self._grep([('b.c', 40)])
        with terminal.capture():
            held = control.drift_load_bearing(info, ['a.h'], 'ci/master')
        self.assertEqual(held['a.h'][0][2], 'changes')

    def test_no_users(self):
        """Test that a name nothing uses does not hold anything back"""
        info = self._info('a.h', [1])
        self._grep([])
        with terminal.capture():
            held = control.drift_load_bearing(info, ['a.h'], 'ci/master')
        self.assertEqual(held, {})


class TestDriftBuild(unittest.TestCase):
    """Tests for checking that a revert still builds"""

    def tearDown(self):
        """Clean up test fixtures"""
        command.TEST_RESULT = None

    @staticmethod
    def _args(**kwargs):
        """Build arguments for choosing a build command"""
        args = {'build_cmd': None, 'no_build': False}
        args.update(kwargs)
        return argparse.Namespace(**args)

    def test_default_command(self):
        """Test that the default build command is used"""
        with mock.patch.object(gitlab, 'get_config_value',
                               return_value=None):
            self.assertEqual(control.drift_build_cmd(self._args()),
                             control.DEFAULT_BUILD_CMD)

    def test_config_command(self):
        """Test that a configured command beats the default"""
        with mock.patch.object(gitlab, 'get_config_value',
                               return_value='make check'):
            self.assertEqual(control.drift_build_cmd(self._args()),
                             'make check')

    def test_argument_wins(self):
        """Test that an explicit command beats the configured one"""
        with mock.patch.object(gitlab, 'get_config_value',
                               return_value='make check'):
            self.assertEqual(
                control.drift_build_cmd(self._args(build_cmd='um build x')),
                'um build x')

    def test_no_build(self):
        """Test that --no-build turns the check off"""
        self.assertIsNone(control.drift_build_cmd(self._args(no_build=True)))

    def test_build_passes(self):
        """Test that a successful build reports no errors"""
        command.TEST_RESULT = command.CommandResult(return_code=0)
        with terminal.capture():
            built, errors = control.drift_build_ok('true')
        self.assertTrue(built)
        self.assertEqual(errors, '')

    def test_build_fails_reports_errors(self):
        """Test that a failed build returns the first error lines

        The compiler names the symbol and file directly, which is what the
        person reading the failure needs.
        """
        out = ("drivers/clk/clk_sandbox.c:19:20: error: 'struct "
               "sandbox_clk_priv' has no member named 'clk'\n"
               'make[3]: *** [drivers/clk/clk_sandbox.o] Error 1\n')
        command.TEST_RESULT = command.CommandResult(combined=out,
                                                    return_code=2)
        with terminal.capture():
            built, errors = control.drift_build_ok('um build sandbox')
        self.assertFalse(built)
        self.assertIn('has no member named', errors)

    def test_shell_operators_work(self):
        """Test that a chained command runs as written

        Splitting into words hands '&&' to the first program, which fails in
        a way that looks like the revert being at fault - and since every
        area then declines, it reads as caution rather than a broken command.
        """
        command.TEST_RESULT = None
        with terminal.capture():
            self.assertEqual(control.drift_build_ok('true && true')[0], True)
            self.assertEqual(control.drift_build_ok('true && false')[0], False)

    def test_build_error_lines_capped(self):
        """Test that a long build failure is trimmed"""
        out = chr(10).join(f'error line {num}' for num in range(50))
        command.TEST_RESULT = command.CommandResult(combined=out,
                                                    return_code=2)
        with terminal.capture():
            _, errors = control.drift_build_ok('um build sandbox')
        self.assertEqual(len(errors.splitlines()),
                         control.BUILD_ERROR_LINES)


class TestAbsentOrigin(unittest.TestCase):
    """Tests for tracing the commit which adds an absent file"""

    def tearDown(self):
        """Clean up test fixtures"""
        command.TEST_RESULT = None

    def test_partial_declines(self):
        """Test that a commit with other files still absent is partial

        Restoring one file of a commit leaves half a change: the Makefile
        entry which builds it may still be missing.
        """
        origin = {'a.c': ('c' * 40, 'Add the thing', control.ORIGIN_RECORDED)}

        def handle(**_):
            return command.CommandResult(
                stdout='A\ta.c\nA\tb.c\nM\tMakefile\n')

        command.TEST_RESULT = handle
        with terminal.capture():
            partial = control.drift_absent_partial(origin, {'a.c', 'b.c'})
        # b.c is another added file still absent; the Makefile is one the
        # commit changes, whose hunks are missing too
        self.assertEqual(partial['a.c'][3], ['b.c'])
        self.assertEqual(partial['a.c'][4], ['Makefile'])

    def test_modified_files_make_it_partial(self):
        """Test that a commit which also changes existing files is partial

        Restoring the added file alone leaves the Makefile entry which
        builds it still missing, so the file lands inert.
        """
        origin = {'a.c': ('c' * 40, 'Add the thing', control.ORIGIN_RECORDED)}

        def handle(**_):
            return command.CommandResult(stdout='A\ta.c\nM\tMakefile\n')

        command.TEST_RESULT = handle
        with terminal.capture():
            partial = control.drift_absent_partial(origin, {'a.c'})
        self.assertIn('a.c', partial)
        self.assertEqual(partial['a.c'][4], ['Makefile'])

    def test_complete_allowed(self):
        """Test that the last file of a commit is not partial"""
        origin = {'a.c': ('c' * 40, 'Add the thing', control.ORIGIN_RECORDED)}

        def handle(**_):
            return command.CommandResult(stdout='A\ta.c\n')

        command.TEST_RESULT = handle
        with terminal.capture():
            partial = control.drift_absent_partial(origin, {'a.c'})
        self.assertEqual(partial, {})


class TestDriftPartial(unittest.TestCase):
    """Tests for finding a revert which splits an upstream commit"""

    def tearDown(self):
        """Clean up test fixtures"""
        command.TEST_RESULT = None

    def test_upstream_lines(self):
        """Test finding the upstream lines a hunk puts back"""
        hunk = drift.Hunk('a.c', 10, 3, [11],
                          ['@@ -20,3 +10,3 @@', ' keep', '-upstream',
                           '+downstream', ' keep', '-also upstream'], 'f')
        self.assertEqual(drift.upstream_lines(hunk), [21, 23])

    def test_upstream_lines_added_only(self):
        """Test that a hunk which only adds lines puts nothing back"""
        hunk = drift.Hunk('a.c', 1, 2, [2], ['@@ -1 +1,2 @@', ' x', '+y'],
                          'f')
        self.assertEqual(drift.upstream_lines(hunk), [])

    def test_upstream_lines_bad_header(self):
        """Test that a hunk without a valid header puts nothing back"""
        hunk = drift.Hunk('a.c', 1, 1, [], ['@@ bad @@', '-upstream'], 'f')
        self.assertEqual(drift.upstream_lines(hunk), [])

    def test_line_ranges(self):
        """Test collapsing line numbers into blame ranges"""
        self.assertEqual(drift.line_ranges([7, 3, 4, 5, 9, 4]),
                         [(3, 5), (7, 7), (9, 9)])
        self.assertEqual(drift.line_ranges([]), [])

    def test_change_present_added(self):
        """Test that a change is present when its added lines are there"""
        patch = ('--- a/x.h\n+++ b/x.h\n@@ -1 +1,2 @@\n'
                 '+\tstruct udevice *dev;\n }\n')
        self.assertTrue(drift.change_present(
            patch, 'struct a {\n\tstruct udevice *dev;\n};\n'))
        self.assertFalse(drift.change_present(patch, 'struct a {\n};\n'))

    def test_change_present_removed(self):
        """Test that a change which only removes lines is judged by them"""
        patch = '@@ -1,2 +1 @@\n-\tstruct clk clk;\n bool probed;\n'
        self.assertTrue(drift.change_present(patch, 'bool probed;\n'))
        self.assertFalse(drift.change_present(
            patch, 'bool probed;\n\tstruct clk clk;\n'))

    def test_change_present_short_lines(self):
        """Test that braces and blank lines say nothing either way"""
        self.assertTrue(drift.change_present('+}\n+\n-{\n', 'other\n'))

    def test_change_present_absent_file(self):
        """Test that a missing file lacks whatever the commit added"""
        self.assertFalse(drift.change_present('+int value_here;\n', None))
        self.assertTrue(drift.change_present('-int value_here;\n', None))

    def test_arrived(self):
        """Test telling whether an upstream commit is downstream"""
        full = 'a' * 40
        with mock.patch.object(control.gitutil, 'is_ancestor',
                               return_value=False):
            self.assertTrue(control.drift_arrived(full, 'ci/master', {full}))
            # A trailer may abbreviate the hash
            self.assertTrue(control.drift_arrived(full, 'ci/master',
                                                  {'a' * 12}))
            self.assertFalse(control.drift_arrived(full, 'ci/master',
                                                   {'b' * 40}))
        with mock.patch.object(control.gitutil, 'is_ancestor',
                               return_value=True):
            self.assertTrue(control.drift_arrived(full, 'ci/master', set()))

    def _partial(self, missing):
        """Run drift_partial() with a.c's drift coming from one commit

        Args:
            missing (list of str): Other files whose change is missing

        Return:
            tuple: Result of drift_partial()
        """
        chash = 'c' * 40
        with mock.patch.object(control, 'drift_origins',
                               return_value={'a.c': {chash}}), \
                mock.patch.object(control, 'drift_cited', return_value=set()), \
                mock.patch.object(control.gitutil, 'merge_base',
                                  return_value='f' * 40), \
                mock.patch.object(control.gitutil, 'is_ancestor',
                                  return_value=False), \
                mock.patch.object(control, 'drift_missing_parts',
                                  return_value=missing), \
                mock.patch.object(control.gitutil, 'commit_summaries',
                                  return_value=['ccccccc Add a member']):
            info = control.DriftInfo('a' * 40, [], {}, [], set(), set(), 0,
                                     [], [])
            return control.drift_partial(info, ['a.c'], 'us/main',
                                         'ci/master')

    def test_partial(self):
        """Test that a revert which splits a commit is reported"""
        partial, whole = self._partial(['include/x.h'])
        self.assertEqual(partial, {'a.c': [('c' * 40, 'Add a member',
                                            ['include/x.h'])]})
        self.assertEqual(whole, {})

    def test_whole(self):
        """Test that a commit the revert brings in entire is not partial"""
        partial, whole = self._partial([])
        self.assertEqual(partial, {})
        self.assertEqual(whole, {'c' * 40: 'Add a member'})

    def test_commit_msg_names_whole(self):
        """Test that the commit message names commits brought in whole"""
        info = control.DriftInfo('a' * 40, [], {}, [], set(), set(), 0, [],
                                 [])
        msg = control.drift_commit_msg('drivers/clk', ['a.c'], info,
                                       {'c' * 40: 'Fix the thing'})
        self.assertIn('never\narrived here', msg)
        self.assertIn(' - ccccccccccc Fix the thing', msg)
        self.assertNotIn('never', control.drift_commit_msg(
            'drivers/clk', ['a.c'], info))

    def test_decline_partial(self):
        """Test that a split commit's file is left out, naming the pick"""
        info = control.DriftInfo('a' * 40, [], {}, [], set(), set(), 0, [],
                                 [])
        args = argparse.Namespace(source='us/main', branch='ci/master')
        split = {'a.c': [('c' * 40, 'Add a member', ['include/x.h'])]}
        with mock.patch.object(control, 'drift_partial',
                               return_value=(split, {})):
            with terminal.capture() as (_, stderr):
                paths, _ = control.drift_decline_partial(
                    info, 'drivers/clk', ['a.c', 'b.c'], args)
        self.assertEqual(paths, ['b.c'])
        self.assertIn('run: pickman pick ccccccccccc', stderr.getvalue())


class TestDriftBoards(unittest.TestCase):
    """Tests for building boards which compile the reverted files"""

    def tearDown(self):
        """Clean up test fixtures"""
        command.TEST_RESULT = None

    @staticmethod
    def _info():
        """Build a DriftInfo with drift in two hunks of one file"""
        hunks = [drift.Hunk('a.c', 10, 3, [11], ['@@ -10,3 +10,3 @@'], 'f'),
                 drift.Hunk('a.c', 40, 0, [], ['@@ -40,2 +39,0 @@'], 'g')]
        return control.DriftInfo(
            'a' * 40, [],
            {'a.c': [drift.Verdict(hunk, drift.DRIFT, None)
                     for hunk in hunks]}, [], set(), set(), 0, [], [])

    def test_codman_boards(self):
        """Test asking codman about the lines each revert touches"""
        calls = []

        def handle(pipe_list=None, **_):
            calls.append(list(pipe_list[0]))
            return command.CommandResult(stdout=json.dumps([
                {'path': 'a.c', 'lines': [10, 12], 'note': None,
                 'boards': {'x': {'arch': 'arm', 'phases': ['U-Boot']}}},
                {'path': 'a.c', 'lines': [40, 40], 'note': None,
                 'boards': {'y': {'arch': 'm68k', 'phases': ['SPL']}}}]))

        command.TEST_RESULT = handle
        with mock.patch.object(control.os.path, 'exists', return_value=True):
            found, preferred = control.drift_codman_boards(self._info(),
                                                           ['a.c'])
        self.assertEqual(found, {'a.c': {'x', 'y'}})
        self.assertEqual(preferred, {'x'})
        # Each hunk's lines are asked about; one which only removes lines
        # still names the line it sits at
        self.assertEqual(calls[0][-2:], ['a.c:10-12', 'a.c:40-40'])

    def test_codman_fails(self):
        """Test that codman failing gives no boards rather than an error"""
        command.TEST_RESULT = command.CommandResult(stdout='',
                                                    stderr='oops',
                                                    return_code=1)
        with mock.patch.object(control.os.path, 'exists', return_value=True):
            with terminal.capture():
                found, _ = control.drift_codman_boards(self._info(), ['a.c'])
        self.assertEqual(found, {'a.c': set()})

    def test_pick_boards(self):
        """Test choosing few boards which build many files"""
        cands = {'a.c': {'x', 'y'}, 'b.c': {'y', 'z'}, 'c.c': {'w'},
                 'd.c': set()}
        self.assertEqual(drift.pick_boards(cands, 4),
                         (['y', 'w'], ['d.c']))
        self.assertEqual(drift.pick_boards(cands, 1),
                         (['y'], ['c.c', 'd.c']))
        # A preferred board wins a tie
        self.assertEqual(drift.pick_boards({'a.c': {'m', 'n'}}, 1, {'n'}),
                         (['n'], []))

    def test_choose_skips_sandbox(self):
        """Test that a file sandbox builds needs no other board"""
        found = {'a.c': {'sandbox', 'x'}, 'b.c': {'y'}}
        with mock.patch.object(control, 'drift_codman_boards',
                               return_value=(found, set())):
            self.assertEqual(control.drift_choose_boards(None, ['a.c', 'b.c'],
                                                         4),
                             (['y'], []))

    def test_check_boards_blames_files(self):
        """Test that a board the revert breaks names the file at fault"""
        calls = []

        def build(boards):
            calls.append(list(boards))
            if len(calls) == 1:
                return {'x': 'drivers/clk/a.c:3:1: error: no member',
                        'y': 'toolchain not found'}
            # Without the revert, only y still fails
            return {'y': 'toolchain not found'}

        with mock.patch.object(control, 'drift_build_boards',
                               side_effect=build), \
                mock.patch.object(control, 'run_git') as run_git:
            with terminal.capture():
                broken, culprits = control.drift_check_boards(
                    ['x', 'y'], ['drivers/clk/a.c', 'drivers/clk/b.c'])
        self.assertEqual(list(broken), ['x'])
        self.assertEqual(culprits, ['drivers/clk/a.c'])
        self.assertEqual(calls[1], ['x', 'y'])
        run_git.assert_any_call(['stash'])
        run_git.assert_any_call(['stash', 'pop'])

    def test_build_boards_warnings_pass(self):
        """Test that warnings alone, such as a missing blob, pass"""
        command.TEST_RESULT = command.CommandResult(
            stdout='Missing blob', return_code=control.BUILDMAN_WARNINGS)
        with terminal.capture():
            self.assertEqual(control.drift_build_boards(['x']), {})
        command.TEST_RESULT = command.CommandResult(
            stdout='a.c:1: error: oops', return_code=100)
        with terminal.capture():
            self.assertEqual(control.drift_build_boards(['x']),
                             {'x': 'a.c:1: error: oops'})


class TestDriftRenamesAndHooks(unittest.TestCase):
    """Tests for following renames and spotting hooks nothing calls"""

    def tearDown(self):
        """Clean up test fixtures"""
        command.TEST_RESULT = None

    def test_renames(self):
        """Test listing the renames in a range"""
        command.TEST_RESULT = command.CommandResult(
            stdout='R100\tboard/freescale/a.c\tboard/nxp/a.c\n'
                   'M\tMakefile\nR087\tx.c\ty.c\n')
        self.assertEqual(control.drift_renames('f..b'),
                         [('board/freescale/a.c', 'board/nxp/a.c'),
                          ('x.c', 'y.c')])

    def test_follow_renames(self):
        """Test carrying touched paths through renames, including chains"""
        renames = [('old/a.c', 'mid/a.c'), ('mid/a.c', 'new/a.c'),
                   ('other.c', 'moved.c')]
        self.assertEqual(
            control.drift_follow_renames({'old/a.c'}, renames),
            {'mid/a.c': 'old/a.c', 'new/a.c': 'old/a.c'})

    def test_lines_from(self):
        """Test matching a hunk's downstream lines against a set"""
        hunk = drift.Hunk('a.c', 1, 3, [1, 2], [
            '@@ -1 +1,3 @@', '+\tEVENT_SPY_FULL(EVT_X, fn);',
            '+\tvoid *blob = lookup();', '+}', ' ctx'], 'f')
        self.assertTrue(drift.lines_from(
            hunk, {'EVENT_SPY_FULL(EVT_X, fn);', 'void *blob = lookup();'}))
        self.assertFalse(drift.lines_from(hunk, {'something else'}))

        # Short lines say nothing about where the hunk came from
        hunk = drift.Hunk('a.c', 1, 1, [1], ['@@ -1 +1 @@', '+}'], 'f')
        self.assertFalse(drift.lines_from(hunk, {'}'}))

    def test_credit_moved(self):
        """Test that work added before a rename is credited downstream"""
        hunk = drift.Hunk('new/a.c', 1, 1, [1],
                          ['@@ -1 +1 @@', '-int hook(void *blob)',
                           '+static int spy(void *ctx, struct event *ev)'],
                          'f')
        verdicts = {'new/a.c': [drift.Verdict(hunk, drift.DRIFT, None)]}
        with mock.patch.object(
                control, 'drift_lines_added',
                return_value={'static int spy(void *ctx, struct event *ev)'}):
            control.drift_credit_moved(verdicts, 'new/a.c', 'old/a.c', 'r',
                                       {'c' * 40})
        self.assertEqual(verdicts['new/a.c'][0].state, drift.WANTED)
        self.assertEqual(verdicts['new/a.c'][0].reason,
                         'downstream, as old/a.c')

    def test_restored_functions(self):
        """Test finding the global functions a revert would define"""
        hunk = drift.Hunk('a.c', 1, 1, [], [
            '@@ -1,5 +1 @@', '-int board_fix_fdt(void *blob)',
            '-static int helper(void)', '-int decl(void);',
            '-\treturn other(x);', '-\tif (check(x))', '+int kept(void)'],
            'f')
        self.assertEqual(drift.restored_functions([hunk]), {'board_fix_fdt'})

    def test_callers(self):
        """Test that only calls count, not comments, variables or definitions"""
        command.TEST_RESULT = command.CommandResult(stdout=(
            'up:common/board_f.c:783:\treturn board_fix_fdt(blob);\n'
            'up:a.c:10:int board_fix_fdt(void *fdt)\n'
            'up:b.c:3: * called by board_fix_fdt() early on\n'
            'up:c.c:7:\tif (board_fix_fdt && x)\n'
            'up:self.c:9:\tboard_fix_fdt(blob);\n'))
        self.assertEqual(control.drift_callers('up', 'board_fix_fdt',
                                               'self.c'),
                         ['common/board_f.c'])

    def test_dead_hooks(self):
        """Test declining a revert which adds a hook nothing here calls"""
        hunk = drift.Hunk('board/x.c', 1, 1, [],
                          ['@@ -1 +1 @@', '-int board_fix_fdt(void *blob)',
                           '+static int spy(void *ctx, struct event *ev)'],
                          'f')
        info = control.DriftInfo(
            'u' * 40, [], {'board/x.c': [drift.Verdict(hunk, drift.DRIFT,
                                                        None)]},
            [], set(), set(), 0, [], [])

        def callers(ref, name, path):  # pylint: disable=unused-argument
            return ['common/board_f.c'] if ref == 'u' * 40 else []

        with mock.patch.object(control, 'drift_callers', side_effect=callers):
            self.assertEqual(
                control.drift_dead_hooks(info, ['board/x.c'], 'ci/master'),
                {'board/x.c': [('board_fix_fdt', 'common/board_f.c')]})
        # Still called downstream, so nothing to decline
        with mock.patch.object(control, 'drift_callers',
                               return_value=['common/board_f.c']):
            self.assertEqual(
                control.drift_dead_hooks(info, ['board/x.c'], 'ci/master'),
                {})


class TestClaudeCli(unittest.TestCase):
    """Tests for finding and naming the Claude Code binary in use"""

    def setUp(self):
        """Set up test fixtures"""
        self.old_env = os.environ.get('CLAUDE_CLI')
        self.old_announced = claude.announced

    def tearDown(self):
        """Clean up test fixtures"""
        if self.old_env is None:
            os.environ.pop('CLAUDE_CLI', None)
        else:
            os.environ['CLAUDE_CLI'] = self.old_env
        claude.announced = self.old_announced

    def test_override_wins(self):
        """Test that CLAUDE_CLI beats the copy bundled with the SDK"""
        os.environ['CLAUDE_CLI'] = '/somewhere/claude'
        path, bundled = claude.find_cli()
        self.assertEqual(path, '/somewhere/claude')
        self.assertFalse(bundled)

    def test_option_passed_to_sdk(self):
        """Test that an override is handed to the SDK, not just reported"""
        os.environ['CLAUDE_CLI'] = '/somewhere/claude'
        self.assertEqual(claude.cli_path_option(),
                         {'cli_path': '/somewhere/claude'})

    def test_no_option_for_bundled(self):
        """Test that the SDK is left to find its own copy when that wins"""
        os.environ.pop('CLAUDE_CLI', None)
        with mock.patch.object(claude, 'find_cli',
                               return_value=('/sdk/_bundled/claude', True)):
            self.assertEqual(claude.cli_path_option(), {})

    def test_newer_on_path_wins(self):
        """Test that a newer copy on the path beats the bundled one

        The SDK would run its bundled copy, which 'claude update' never
        touches, so an update to the one on the path must be handed over.
        """
        os.environ.pop('CLAUDE_CLI', None)
        versions = {'/sdk/_bundled/claude': '2.1.117',
                    '/home/me/.local/bin/claude': '2.1.260'}
        with mock.patch.object(claude, 'find_bundled_cli',
                               return_value='/sdk/_bundled/claude'), \
             mock.patch.object(claude.shutil, 'which',
                               return_value='/home/me/.local/bin/claude'), \
             mock.patch.object(claude, 'get_cli_version',
                               side_effect=versions.get):
            self.assertEqual(claude.find_cli(),
                             ('/home/me/.local/bin/claude', False))
            self.assertEqual(claude.cli_path_option(),
                             {'cli_path': '/home/me/.local/bin/claude'})

    def test_newer_bundled_wins(self):
        """Test that the bundled copy is kept when it is the newer one"""
        os.environ.pop('CLAUDE_CLI', None)
        versions = {'/sdk/_bundled/claude': '2.1.300',
                    '/home/me/.local/bin/claude': '2.1.260'}
        with mock.patch.object(claude, 'find_bundled_cli',
                               return_value='/sdk/_bundled/claude'), \
             mock.patch.object(claude.shutil, 'which',
                               return_value='/home/me/.local/bin/claude'), \
             mock.patch.object(claude, 'get_cli_version',
                               side_effect=versions.get):
            self.assertEqual(claude.find_cli(),
                             ('/sdk/_bundled/claude', True))

    def test_only_one_copy(self):
        """Test that whichever copy exists is used when there is only one"""
        os.environ.pop('CLAUDE_CLI', None)
        with mock.patch.object(claude, 'find_bundled_cli',
                               return_value=None), \
             mock.patch.object(claude.shutil, 'which',
                               return_value='/usr/bin/claude'):
            self.assertEqual(claude.find_cli(), ('/usr/bin/claude', False))
        with mock.patch.object(claude, 'find_bundled_cli',
                               return_value='/sdk/_bundled/claude'), \
             mock.patch.object(claude.shutil, 'which', return_value=None):
            self.assertEqual(claude.find_cli(),
                             ('/sdk/_bundled/claude', True))

    def test_parse_version(self):
        """Test that versions compare numerically, not as strings"""
        self.assertGreater(claude.parse_version('2.1.260'),
                           claude.parse_version('2.1.99'))
        self.assertEqual(claude.parse_version('2.1.117-beta'), (2, 1, 117))
        self.assertEqual(claude.parse_version(None), ())
        self.assertGreater(claude.parse_version('0.0.1'),
                           claude.parse_version(None))

    def test_describe_says_where_from(self):
        """Test that the description says where the binary came from

        Which copy is running matters as much as its version: one bundled
        with the SDK is not touched by 'claude update'.
        """
        with mock.patch.object(claude, 'find_cli',
                               return_value=('/x/claude', True)), \
             mock.patch.object(claude, 'get_cli_version',
                               return_value='2.1.167'):
            self.assertEqual(claude.describe_cli(),
                             'Claude Code 2.1.167 (bundled with '
                             'claude-agent-sdk)')

    def test_announced_once(self):
        """Test that a run with several agents says it only once"""
        claude.announced = False
        tout.init(tout.INFO)
        try:
            with mock.patch.object(claude, 'describe_cli',
                                   return_value='Claude Code 1.2.3 (x)'):
                with terminal.capture() as (stdout, stderr):
                    claude.announce_cli()
                    claude.announce_cli()
            both = stdout.getvalue() + stderr.getvalue()
        finally:
            tout.init(tout.WARNING)
        self.assertEqual(both.count('Claude Code'), 1)


class TestFatalAgentError(unittest.TestCase):
    """Tests for spotting an agent failure which will always repeat"""

    def setUp(self):
        """Set up test fixtures"""
        self.old = claude.fatal_seen
        claude.fatal_seen = None

    def tearDown(self):
        """Clean up test fixtures"""
        claude.fatal_seen = self.old

    def test_version_error_is_fatal(self):
        """Test that a version mismatch is seen as a setup problem"""
        self.assertTrue(claude.is_fatal_error(
            'Claude Code 2.1.117 does not support this model; version '
            "2.1.251 or newer is required. Run 'claude update'"))

    def test_login_error_is_fatal(self):
        """Test that a missing login is seen as a setup problem"""
        self.assertTrue(claude.is_fatal_error('authentication_error'))

    def test_ordinary_failure_is_not(self):
        """Test that a failure in the work itself is not called fatal"""
        self.assertFalse(claude.is_fatal_error('merge conflict in foo.c'))
        self.assertFalse(claude.is_fatal_error('Command failed with code 1'))

    def test_reports_and_records(self):
        """Test that a fatal failure is reported and remembered

        A caller which loops needs to know, or it retries the same broken
        setup for ever and buries the reason in identical errors.
        """
        with terminal.capture() as (_, stderr):
            claude._report_failure(RuntimeError('authentication_error'))
        out = stderr.getvalue()
        self.assertIn('problem with the setup', out)
        self.assertTrue(claude.fatal_seen)

    def test_ordinary_failure_not_recorded(self):
        """Test that an ordinary failure does not stop a loop"""
        with terminal.capture() as (_, stderr):
            claude._report_failure(RuntimeError('conflict in foo.c'))
        self.assertIn('Agent failed', stderr.getvalue())
        self.assertIsNone(claude.fatal_seen)



def _git(cwd, *args):
    """Run a git command for the tests, returning its stripped output"""
    return subprocess.run(['git', '-C', cwd] + list(args), check=True,
                          capture_output=True, text=True).stdout.strip()


def _git_init(path, bare=False):
    """Create a git repository with an identity set up"""
    subprocess.run(['git', 'init', '-q', '-b', 'master'] +
                   (['--bare'] if bare else []) + [path],
                   check=True, capture_output=True)
    if not bare:
        _git(path, 'config', 'user.email', 'test@test.com')
        _git(path, 'config', 'user.name', 'Test')


class HistoryRepo(unittest.TestCase):
    """Base class for tests with a branch which has its own history entry"""

    def setUp(self):
        """Set up a repo whose branch and master both add history entries"""
        self.test_dir = tempfile.mkdtemp()
        self.orig_dir = os.getcwd()
        self.repo = self.test_dir
        _git_init(self.repo)
        self.first = self._entry('first')
        self.cherry = self._entry('cherry')
        self.other = self._entry('other')
        self._commit({'a.c': 'one\ntwo\n',
                      control.HISTORY_FILE: self.first}, 'Initial')
        _git(self.repo, 'checkout', '-q', '-b', 'cherry')
        self._commit({'a.c': 'one\ntwo changed\n'}, 'Change a.c')
        self._commit({control.HISTORY_FILE: self.first + self.cherry},
                     'Record cherry')
        _git(self.repo, 'checkout', '-q', 'master')
        self._commit({control.HISTORY_FILE: self.first + self.other},
                     'Record other')
        _git(self.repo, 'checkout', '-q', 'cherry')
        os.chdir(self.repo)

    def tearDown(self):
        """Remove the repo"""
        os.chdir(self.orig_dir)
        shutil.rmtree(self.test_dir)

    @staticmethod
    def _entry(branch):
        """Make a history entry like the ones which pickman writes"""
        return (f'## 2026-11-02: us/main\n\nBranch: {branch}\n\nCommits:\n'
                f'- abc {branch}\n\n### Conversation log\nDone\n\n---\n\n')

    def _commit(self, files, subject):
        """Write some files and commit them"""
        for fname, data in files.items():
            tools.write_file(os.path.join(self.repo, fname), data,
                             binary=False)
        _git(self.repo, 'add', '-A')
        _git(self.repo, 'commit', '-q', '-m', subject)

    def _log(self, ref='HEAD'):
        """Get the subjects of the commits in a branch, newest first"""
        return _git(self.repo, 'log', '--format=%s', ref).splitlines()

    def _history(self):
        """Read the history file in the work tree"""
        return tools.read_file(control.HISTORY_FILE, binary=False)


class TestWriteHistory(HistoryRepo):
    """Tests for committing the history entry for a cherry-pick"""

    def _write(self, branch='cherry'):
        """Write the history entry for the test commits

        Returns:
            tuple: (bool from write_history(), stderr output)
        """
        commits = [control.CommitInfo('a' * 40, 'a' * 12, 'A fix', 'Me')]
        with terminal.capture() as (_, stderr):
            ok = control.write_history('us/main', commits, branch, 'Done')
        return ok, stderr.getvalue()

    def test_on_branch(self):
        """Test that the entry is committed on the cherry-pick branch"""
        self.assertTrue(self._write()[0])
        self.assertEqual('pickman: Record cherry-pick of 1 commits from '
                         'us/main', self._log('cherry')[0])

    def test_detached(self):
        """Test that a detached HEAD does not take the entry"""
        _git(self.repo, 'checkout', '-q', '--detach', 'master')
        self.assertTrue(self._write()[0])
        self.assertEqual('cherry', _git(self.repo, 'rev-parse',
                                        '--abbrev-ref', 'HEAD'))
        self.assertIn('pickman: Record cherry-pick', self._log('cherry')[0])
        self.assertEqual('Record other', self._log('master')[0])

    def test_no_branch(self):
        """Test that the entry is not committed if the branch is missing"""
        _git(self.repo, 'checkout', '-q', '--detach', 'master')
        ok, err = self._write('missing')
        self.assertFalse(ok)
        self.assertIn('Cannot check out missing cleanly, so its '
                      '.pickman-history entry is not committed', err)
        self.assertEqual('Record other', self._log()[0])

    def test_dirty(self):
        """Test that the entry is not committed with other changes"""
        tools.write_file('a.c', 'stray\n', binary=False)
        ok, err = self._write()
        self.assertFalse(ok)
        self.assertIn('Cannot check out cherry cleanly', err)
        self.assertEqual('Record cherry', self._log()[0])


class TestFindMissing(unittest.TestCase):
    """Tests for finding the commits of a set which are not on its branch"""

    def setUp(self):
        """Set up a repo with upstream commits and a branch which picks some"""
        self.test_dir = tempfile.mkdtemp()
        self.orig_dir = os.getcwd()
        self.repo = self.test_dir
        _git_init(self.repo)
        self._commit('a.c', 'Initial')
        _git(self.repo, 'branch', 'ci/master')
        self.commits = [
            self._commit('b.c', 'Pick one'),
            self._commit('c.c', 'Already there'),
            self._commit('d.c', 'configs: Resync with savedefconfig'),
            self._commit('tools/binman/e.py', 'binman: Change it'),
            self._commit('f.c', 'Skipped by the agent'),
            self._commit('g.c', 'Pick two'),
            self._commit('h.c', 'Marked as failed'),
            self._commit('i.c', 'Never reached'),
            self._commit(None, 'Empty'),
        ]
        _git(self.repo, 'checkout', '-q', '-b', 'cherry', 'ci/master')
        for commit in self.commits[0], self.commits[5]:
            _git(self.repo, 'cherry-pick', '-x', commit.hash)
        _git(self.repo, 'commit', '-q', '--allow-empty', '-m',
             'Marked as failed [FAILED]\n\n(would-be cherry picked from '
             f'commit {self.commits[6].hash})')
        os.chdir(self.repo)

    def tearDown(self):
        """Remove the repo"""
        os.chdir(self.orig_dir)
        shutil.rmtree(self.test_dir)

    def _commit(self, fname, subject):
        """Add a file, if given, and commit it

        Returns:
            CommitInfo: The commit
        """
        if fname:
            path = os.path.join(self.repo, fname)
            os.makedirs(os.path.dirname(path), exist_ok=True)
            tools.write_file(path, f'{subject}\n', binary=False)
            _git(self.repo, 'add', fname)
        _git(self.repo, 'commit', '-q', '--allow-empty', '-m', subject)
        chash = _git(self.repo, 'rev-parse', 'HEAD')
        return control.CommitInfo(chash, chash[:12], subject, 'Test')

    def test_stops_part_way(self):
        """Test a branch which stops part-way through its set"""
        commits = self.commits
        missing = control.find_missing(commits, 'cherry',
                                       {commits[1].hash: 'abc'},
                                       ['tools/binman'])
        self.assertEqual([commits[4], commits[6], commits[7], commits[8]],
                         missing)

        # A change to a tool which is still in the tree must be picked
        missing = control.find_missing(commits, 'cherry', {}, [])
        self.assertEqual([commits[1], commits[3], commits[4], commits[6],
                          commits[7], commits[8]], missing)

        # Nothing is missing once the rest are picked
        for idx in 1, 3, 4, 6, 7, 8:
            _git(self.repo, 'cherry-pick', '-x', '--allow-empty',
                 commits[idx].hash)
        self.assertEqual([], control.find_missing(commits, 'cherry', {}, []))

    def test_note(self):
        """Test describing the commits which are not on the branch"""
        self.assertEqual('', control.missing_note([]))
        self.assertEqual(
            "### Not picked\n\nThese commits are not on the branch, so they "
            "are parked as conflicts, for 'pickman parked --retry' to take "
            f"again:\n\n- `{self.commits[7].chash}` Never reached\n"
            f"- `{self.commits[8].chash}` Empty\n\n",
            control.missing_note(self.commits[7:]))


class TestKeepVersion(unittest.TestCase):
    """Tests for keeping this tree's version numbers on a picked branch"""

    def setUp(self):
        """Set up a branch with commits which change the version"""
        self.test_dir = tempfile.mkdtemp()
        self.orig_dir = os.getcwd()
        self.addCleanup(shutil.rmtree, self.test_dir)
        self.addCleanup(os.chdir, self.orig_dir)
        _git_init(self.test_dir)
        os.chdir(self.test_dir)
        self.ours = TestDriftVersion.MAKEFILE
        self._commit({'Makefile': self.ours, 'doc.rst': 'old\n'}, 'Initial')
        _git(self.test_dir, 'checkout', '-q', '-b', 'cherry')
        self.first = self._commit({'a.c': 'a\n'}, 'Add a.c')
        theirs = self.ours.replace('02', '10').replace('-rc1', '-rc5')
        self._commit({'Makefile': theirs, 'doc.rst': 'rc5\n'},
                     'Prepare v2026.10-rc5',
                     '(cherry picked from commit abc)')
        theirs = theirs.replace('-rc5', '')
        self._commit({'Makefile': theirs}, 'Prepare v2026.10')
        self._commit({'Makefile': theirs.replace('NAME =', 'NAME = x')},
                     'Set the name')

    def _commit(self, files, subject, body=''):
        """Write some files and commit them, returning the commit's hash"""
        for fname, data in files.items():
            tools.write_file(fname, data, binary=False)
        _git(self.test_dir, 'add', '-A')
        _git(self.test_dir, 'commit', '-q', '--author', 'Up <up@x.org>', '-m',
             subject + (f'\n\n{body}' if body else ''))
        return _git(self.test_dir, 'rev-parse', 'HEAD')

    def _show(self, ref, path='Makefile'):
        """Read a file from a commit"""
        return _git(self.test_dir, 'show', f'{ref}:{path}') + '\n'

    def test_keep(self):
        """Test that the version changes are left out of each commit"""
        with terminal.capture():
            changed = control.keep_version('master', 'cherry')
        self.assertEqual(['Prepare v2026.10-rc5', 'Prepare v2026.10'],
                         changed)

        # A commit before the first change is left as it is
        self.assertEqual(self.first, _git(self.test_dir, 'rev-parse',
                                          'cherry~3'))
        for ref in ('cherry~2', 'cherry~1'):
            self.assertEqual(self.ours, self._show(ref))
        self.assertEqual(self.ours.replace('NAME =', 'NAME = x'),
                         self._show('cherry'))

        # The rest of a commit stays, and one with nothing left is empty
        self.assertEqual('rc5\n', self._show('cherry~2', 'doc.rst'))
        self.assertEqual('', _git(self.test_dir, 'diff', 'cherry~2',
                                  'cherry~1'))

        # The message says so, and the author is kept
        msg = _git(self.test_dir, 'log', '-1', '--format=%B', 'cherry~2')
        self.assertTrue(msg.endswith('(cherry picked from commit abc)\n\n'
                                     + control.VERSION_NOTE))
        self.assertNotIn(control.VERSION_NOTE, _git(
            self.test_dir, 'log', '-1', '--format=%B', 'cherry'))
        self.assertEqual('Up <up@x.org>', _git(
            self.test_dir, 'log', '-1', '--format=%an <%ae>', 'cherry~1'))

        # The branch is checked out, so the work tree follows it
        self.assertEqual(self.ours.replace('NAME =', 'NAME = x'),
                         tools.read_file('Makefile', binary=False))
        self.assertEqual('', _git(self.test_dir, 'status', '--porcelain'))

        # Running it again changes nothing
        tip = _git(self.test_dir, 'rev-parse', 'cherry')
        self.assertEqual([], control.keep_version('master', 'cherry'))
        self.assertEqual(tip, _git(self.test_dir, 'rev-parse', 'cherry'))

    def test_not_checked_out(self):
        """Test rewriting a branch which is not checked out"""
        _git(self.test_dir, 'checkout', '-q', 'master')
        with terminal.capture():
            self.assertEqual(2, len(control.keep_version('master', 'cherry')))
        self.assertEqual(self.ours, self._show('cherry~1'))
        self.assertEqual('master', _git(self.test_dir, 'rev-parse',
                                        '--abbrev-ref', 'HEAD'))

    def test_failure(self):
        """Test that a branch which cannot be rewritten is reported"""
        with terminal.capture() as (_, stderr):
            self.assertFalse(control.keep_version_ok('master', 'missing'))
        self.assertIn('missing: cannot leave out the change to the version '
                      'numbers', stderr.getvalue())
        with terminal.capture():
            self.assertTrue(control.keep_version_ok('master', 'cherry'))


class TestHistoryConflict(HistoryRepo):
    """Tests for an MR which conflicts with master only in the history"""

    def setUp(self):
        """Set up remote branches for the MR and its target"""
        super().setUp()
        _git(self.repo, 'update-ref', 'refs/remotes/ci/cherry', 'cherry')
        _git(self.repo, 'update-ref', 'refs/remotes/ci/master', 'master')
        self.db_path = os.path.join(self.test_dir, 'pickman.db')

    def tearDown(self):
        """Close the database"""
        database.Database.instances.clear()
        super().tearDown()

    # pylint: disable-next=too-many-arguments
    def _review(self, last=(200, 'failed'), push_error=None,
                conflicts=True, fix=None, approvers=None):
        """Process the MR, as GitLab reports that it needs a rebase

        Args:
            last (tuple): (pipeline_id, status) of the MR's last pipeline
                which ran, or None
            push_error (Exception): Error for the push to raise, or None
            conflicts (bool): True if GitLab reports that the MR has
                conflicts, False if it is just behind
            fix (str): How the pipeline fix handled pipeline 200, '' if it
                has yet to look at it, or None if it does not run
            approvers (list of str): Users who have approved the MR, or
                None if the approvals cannot be read

        Returns:
            tuple: (result, Mock, Mock, Mock) for the result of
                process_single_mr() and for the agent, for pushes and for
                replies to the MR
        """
        merge_req = gitlab.PickmanMr(
            iid=100, title='[pickman] Test MR', source_branch='cherry',
            description='Test', web_url='https://gitlab.com/mr/100',
            has_conflicts=conflicts, needs_rebase=True,
            pipeline_status='skipped', pipeline_id=201)
        with terminal.capture():
            dbs = database.Database(self.db_path)
            dbs.start()
            if fix:
                dbs.pfix_add(100, 200, 0, fix)
            with mock.patch.object(gitlab, 'get_mr_comments',
                                   return_value=[]), \
                 mock.patch.object(gitlab, 'get_last_pipeline',
                                   return_value=last), \
                 mock.patch.object(agent, 'handle_mr_comments',
                                   return_value=(False, 'No')) as m_agent, \
                 mock.patch.object(gitlab, 'push_branch',
                                   side_effect=push_error) as push, \
                 mock.patch.object(gitlab, 'reply_to_mr') as reply, \
                 mock.patch.object(gitlab, 'get_mr_approvers',
                                   return_value=approvers):
                result = control.process_single_mr('ci', merge_req, dbs,
                                                   'master',
                                                   fix is not None)
            dbs.close()
        return result, m_agent, push, reply

    def test_detect(self):
        """Test telling a history conflict from a real one"""
        self.assertTrue(control.history_only_conflict('master', 'cherry'))
        _git(self.repo, 'checkout', '-q', 'master')
        self._commit({'a.c': 'one\ntwo on master\n'}, 'Clash')
        self.assertFalse(control.history_only_conflict('master', 'cherry'))

    def test_rebased(self):
        """Test that the branch is rebased and pushed without the agent"""
        result, m_agent, push, reply = self._review()
        self.assertEqual(1, result)
        m_agent.assert_not_called()
        self.assertEqual(['Record cherry', 'Change a.c', 'Record other',
                          'Initial'], self._log('cherry'))
        _git(self.repo, 'checkout', '-q', 'cherry')
        self.assertEqual(self.first + self.other + self.cherry,
                         self._history())
        push.assert_called_once_with('ci', 'cherry', force=True,
                                     skip_ci=False)
        self.assertIn('the only conflict is in .pickman-history',
                      reply.call_args[0][2])

    def test_already_rebased(self):
        """Test an MR which GitLab still flags after it is rebased"""
        self._review()
        _git(self.repo, 'update-ref', 'refs/remotes/ci/cherry', 'cherry')
        result, m_agent, push, reply = self._review()
        self.assertEqual(0, result)
        m_agent.assert_not_called()
        push.assert_not_called()
        reply.assert_not_called()

    def test_rebased_passed(self):
        """Test that a passing pipeline is not run again after a rebase"""
        result, m_agent, push, reply = self._review((200, 'success'))
        self.assertEqual(1, result)
        m_agent.assert_not_called()
        push.assert_called_once_with('ci', 'cherry', force=True, skip_ci=True)
        self.assertIn('Pipeline 200 passed, so it is not run again',
                      reply.call_args[0][2])

    def test_waits_for_pipeline(self):
        """Test that a running pipeline is left to finish first"""
        for conflicts in (True, False):
            result, m_agent, push, _ = self._review((200, 'running'),
                                                    conflicts=conflicts)
            self.assertEqual(0, result)
            m_agent.assert_not_called()
            push.assert_not_called()
            self.assertEqual(['Record cherry', 'Change a.c', 'Initial'],
                             self._log('cherry'))

    def test_behind_passed(self):
        """Test rebasing a branch which is behind, once its pipeline passes"""
        result, m_agent, push, reply = self._review((200, 'success'),
                                                    conflicts=False)
        self.assertEqual(1, result)
        m_agent.assert_not_called()
        self.assertEqual(['Record cherry', 'Change a.c', 'Record other',
                          'Initial'], self._log('cherry'))
        push.assert_called_once_with('ci', 'cherry', force=True, skip_ci=True)
        reply.assert_not_called()

    def test_behind_approved(self):
        """Test that an approved branch which is behind is left alone

        A push would reset the approval, while GitLab's rebase when the MR
        is merged keeps it.
        """
        with mock.patch.object(control.tout, 'info') as info:
            result, m_agent, push, reply = self._review(
                (200, 'success'), conflicts=False, approvers=['sjg'])
        self.assertEqual(0, result)
        m_agent.assert_not_called()
        push.assert_not_called()
        reply.assert_not_called()
        self.assertEqual(['Record cherry', 'Change a.c', 'Initial'],
                         self._log('cherry'))
        info.assert_any_call(
            'MR !100: approved, so leaving the rebase to the merge')

        # With no approvals, or none which can be read, it is rebased
        for approvers in ([], None):
            result, _, push, _ = self._review((200, 'success'),
                                              conflicts=False,
                                              approvers=approvers)
            self.assertEqual(1, result)
            push.assert_called_once()

    def test_rebased_approved(self):
        """Test that an approved MR is told that it needs approving again"""
        result, _, push, reply = self._review((200, 'success'),
                                              approvers=['sjg'])
        self.assertEqual(1, result)
        push.assert_called_once_with('ci', 'cherry', force=True, skip_ci=True)
        self.assertTrue(reply.call_args[0][2].endswith(
            'Pipeline 200 passed, so it is not run again. The push resets '
            'the approval, so this needs approving again.'))

        # Without an approval, nothing is said about it
        result, _, push, reply = self._review((200, 'success'))
        self.assertEqual(1, result)
        self.assertNotIn('approv', reply.call_args[0][2])

    def test_waits_for_fix(self):
        """Test that a failure is left to the pipeline fix to look at"""
        result, m_agent, push, _ = self._review(fix='')
        self.assertEqual(0, result)
        m_agent.assert_not_called()
        push.assert_not_called()

    def test_not_series(self):
        """Test that failures which are not the series' do not run again"""
        result, _, push, reply = self._review(fix='shared')
        self.assertEqual(1, result)
        push.assert_called_once_with('ci', 'cherry', force=True, skip_ci=True)
        self.assertIn('Pipeline 200 failed only in jobs which fail in other '
                      'merge requests too, or in the lab, so it is not run '
                      'again.', reply.call_args[0][2])

    def test_series_failure(self):
        """Test that a failure which may be the series' runs again"""
        result, _, push, reply = self._review(fix='failure')
        self.assertEqual(1, result)
        push.assert_called_once_with('ci', 'cherry', force=True,
                                     skip_ci=False)
        self.assertNotIn('not run again', reply.call_args[0][2])

    def test_behind_lab(self):
        """Test rebasing a branch which is behind, after a lab failure"""
        result, _, push, reply = self._review(conflicts=False, fix='lab')
        self.assertEqual(1, result)
        push.assert_called_once_with('ci', 'cherry', force=True, skip_ci=True)
        reply.assert_not_called()

    def test_behind_not_passed(self):
        """Test that a branch which is behind waits for a pipeline to pass"""
        for last in ((200, 'failed'), (200, 'canceled'), None):
            result, m_agent, push, reply = self._review(last,
                                                        conflicts=False)
            self.assertEqual(0, result)
            m_agent.assert_not_called()
            push.assert_not_called()
            reply.assert_not_called()
            self.assertEqual(['Record cherry', 'Change a.c', 'Initial'],
                             self._log('cherry'))

    def test_behind_subtree(self):
        """Test that a subtree update which is behind is left alone"""
        with mock.patch.object(control, 'mr_subtree', return_value='dts'):
            result, m_agent, push, _ = self._review((200, 'success'),
                                                    conflicts=False)
        self.assertEqual(0, result)
        m_agent.assert_not_called()
        push.assert_not_called()

    def test_rebased_push_fails(self):
        """Test that a rebased branch which cannot be pushed is reported"""
        result, m_agent, _, reply = self._review(
            push_error=command.CommandExc('push', None))
        self.assertEqual(1, result)
        m_agent.assert_not_called()
        reply.assert_called_once_with(
            'ci', 100, 'Cannot push the rebased branch to the branch. Please '
            "check the branch; pickman's log has the error.")

    def test_cannot_rebase(self):
        """Test falling back to the agent if the rebase fails after all"""
        with mock.patch.object(control, 'rebase_onto',
                               return_value=(False, [])):
            result, m_agent, push, _ = self._review()
        self.assertEqual(1, result)
        m_agent.assert_called_once()
        push.assert_not_called()

    def test_real_conflict(self):
        """Test that a conflict outside the history goes to the agent"""
        _git(self.repo, 'checkout', '-q', 'master')
        self._commit({'a.c': 'one\ntwo on master\n'}, 'Clash')
        _git(self.repo, 'update-ref', 'refs/remotes/ci/master', 'master')
        _git(self.repo, 'checkout', '-q', 'cherry')
        result, m_agent, push, _ = self._review()
        self.assertEqual(1, result)
        m_agent.assert_called_once()
        push.assert_not_called()

class TestAgentRebase(HistoryRepo):
    """Tests for pushing a branch which the agent rebases"""

    def setUp(self):
        """Set up remote branches for the MR and its target"""
        super().setUp()
        _git(self.repo, 'update-ref', 'refs/remotes/ci/cherry', 'cherry')
        _git(self.repo, 'checkout', '-q', 'master')
        self._commit({'b.c': 'new\n'}, 'Add b.c')
        _git(self.repo, 'update-ref', 'refs/remotes/ci/master', 'master')
        _git(self.repo, 'checkout', '-q', 'cherry')
        self.db_path = os.path.join(self.test_dir, 'pickman.db')
        tools.write_file(os.path.join(self.repo, '.git', 'info', 'exclude'),
                         'pickman.db*\n', binary=False)

    def tearDown(self):
        """Close the database"""
        database.Database.instances.clear()
        super().tearDown()

    def _resolve(self, a_c):
        """Rebase the branch as the agent would, with a.c as given"""
        _git(self.repo, 'reset', '-q', '--hard', 'master')
        self._commit({'a.c': a_c}, 'Change a.c')
        self._commit({control.HISTORY_FILE:
                      self.first + self.other + self.cherry}, 'Record cherry')

    def _review(self, a_c='one\ntwo changed\n', last=(200, 'success'),
                comments=()):
        """Process the MR, as GitLab reports that it has conflicts

        Args:
            a_c (str): Contents of a.c after the agent rebases the branch
            last (tuple): (pipeline_id, status) of the MR's last pipeline
                which ran
            comments (list of Comment): Review comments on the MR

        Returns:
            tuple: (Mock, Mock, Mock) for pushes, for pushes which run CI
                and for replies to the MR
        """
        merge_req = gitlab.PickmanMr(
            iid=100, title='[pickman] Test MR', source_branch='cherry',
            description='Test', web_url='https://gitlab.com/mr/100',
            has_conflicts=True, needs_rebase=True,
            pipeline_status='skipped', pipeline_id=201)
        with terminal.capture():
            dbs = database.Database(self.db_path)
            dbs.start()
            with mock.patch.object(gitlab, 'get_mr_comments',
                                   return_value=list(comments)), \
                 mock.patch.object(gitlab, 'get_last_pipeline',
                                   return_value=last), \
                 mock.patch.object(control, 'history_only_conflict',
                                   return_value=False), \
                 mock.patch.object(
                     agent, 'handle_mr_comments',
                     side_effect=lambda *args, **kwargs: (
                         self._resolve(a_c), (True, 'Rebased'))[1]), \
                 mock.patch.object(gitlab, 'update_mr_desc'), \
                 mock.patch.object(control, 'update_history'), \
                 mock.patch.object(control, '_push_with_ci',
                                   return_value='') as push_ci, \
                 mock.patch.object(gitlab, 'push_branch') as push, \
                 mock.patch.object(gitlab, 'reply_to_mr') as reply:
                self.assertEqual(1, control.process_single_mr(
                    'ci', merge_req, dbs, 'master'))
            dbs.close()
        return push, push_ci, reply

    def test_changed_commits(self):
        """Test finding the commits which a rebase changes"""
        old = _git(self.repo, 'rev-parse', 'cherry')
        self._resolve('one\ntwo changed\n')
        self.assertEqual([], control.changed_commits(old, 'HEAD',
                                                     'master'))
        self._resolve('one\ntwo resolved\n')
        self.assertEqual(['Change a.c'],
                         control.changed_commits(old, 'HEAD', 'master'))

    def test_unchanged(self):
        """Test that a rebase which changes no commit does not run CI"""
        push, push_ci, reply = self._review()
        push.assert_called_once_with('ci', 'cherry', force=True, skip_ci=True)
        push_ci.assert_not_called()
        reply.assert_called_once_with(
            'ci', 100,
            'Pipeline 200 passed, so it is not run again after this rebase.')

    def test_changed(self):
        """Test that the commits which a rebase changes are listed"""
        push, push_ci, reply = self._review('one\ntwo resolved\n')
        push.assert_called_once_with('ci', 'cherry', force=True, skip_ci=True)
        push_ci.assert_not_called()
        msg = reply.call_args[0][2]
        self.assertIn('Resolving the conflicts changes these commits', msg)
        self.assertTrue(msg.endswith(':\n- Change a.c'))

    def test_not_good(self):
        """Test that a rebase after a failure runs CI"""
        push, push_ci, reply = self._review(last=(200, 'failed'))
        push.assert_not_called()
        push_ci.assert_called_once()
        reply.assert_not_called()

    def test_comments(self):
        """Test that changes for review comments run CI"""
        comment = gitlab.MrComment(id=1, author='sjg', body='Fix it',
                                   created_at='', resolvable=True,
                                   resolved=False)
        push, push_ci, _ = self._review(comments=[comment])
        push.assert_not_called()
        push_ci.assert_called_once()


class TestRebaseOnto(HistoryRepo):
    """Tests for rebasing a branch which has its own history entry"""

    def test_history_entries_kept(self):
        """Test that history entries on both sides are kept"""
        # A plain rebase cannot merge the history file
        with self.assertRaises(subprocess.CalledProcessError):
            _git(self.repo, 'rebase', 'master')
        _git(self.repo, 'rebase', '--abort')

        names = []
        orig_mkstemp = tempfile.mkstemp

        def mkstemp(**kwargs):
            fd, fname = orig_mkstemp(**kwargs)
            names.append(fname)
            return fd, fname

        with mock.patch.object(control.tempfile, 'mkstemp',
                               side_effect=mkstemp):
            self.assertEqual((True, []), control.rebase_onto('master'))
        self.assertEqual(
            ['Record cherry', 'Change a.c', 'Record other', 'Initial'],
            _git(self.repo, 'log', '--format=%s').splitlines())
        self.assertEqual(self.first + self.other + self.cherry,
                         tools.read_file(control.HISTORY_FILE, binary=False))
        self.assertEqual('one\ntwo changed\n',
                         tools.read_file('a.c', binary=False))

        # The attributes file is removed afterwards
        self.assertEqual(1, len(names))
        self.assertFalse(os.path.exists(names[0]))

    def test_conflict(self):
        """Test that a real conflict aborts the rebase"""
        head = _git(self.repo, 'rev-parse', 'HEAD')
        _git(self.repo, 'checkout', '-q', 'master')
        self._commit({'a.c': 'one\ntwo other\n'}, 'Change a.c differently')
        _git(self.repo, 'checkout', '-q', 'cherry')

        self.assertEqual((False, ['a.c']), control.rebase_onto('master'))
        self.assertEqual(head, _git(self.repo, 'rev-parse', 'HEAD'))
        self.assertFalse(os.path.exists(os.path.join(self.repo, '.git',
                                                     'rebase-merge')))


class TestCheckoutMrBranch(HistoryRepo):
    """Tests for checking out an MR branch which may be out of date"""

    def setUp(self):
        """Push the cherry branch without its history entry"""
        super().setUp()
        _git(self.repo, 'update-ref', 'refs/remotes/ci/cherry', 'cherry~')
        _git(self.repo, 'checkout', '-q', 'master')

    def _push_fix(self):
        """Push a fixed version of the cherry branch, rebased onto master"""
        _git(self.repo, 'checkout', '-q', '-b', 'fixed', 'master')
        self._commit({'a.c': 'one\ntwo fixed\n'}, 'Change a.c')
        _git(self.repo, 'update-ref', 'refs/remotes/ci/cherry', 'fixed')
        _git(self.repo, 'checkout', '-q', 'master')

    def test_local_ahead(self):
        """Test that a local branch with an unpushed entry is used as is"""
        head = _git(self.repo, 'rev-parse', 'cherry')
        control.checkout_mr_branch('ci', 'cherry')
        self.assertEqual('cherry', _git(self.repo, 'branch', '--show-current'))
        self.assertEqual(head, _git(self.repo, 'rev-parse', 'HEAD'))

    def test_remote_ahead(self):
        """Test that work pushed by someone else is kept"""
        self._push_fix()
        with terminal.capture() as (_, err):
            control.checkout_mr_branch('ci', 'cherry')
        self.assertEqual('cherry', _git(self.repo, 'branch', '--show-current'))

        # The old 'Change a.c' goes, but the history entry is carried over
        self.assertEqual(
            ['Record cherry', 'Change a.c', 'Record other', 'Initial'],
            self._log())
        self.assertEqual('one\ntwo fixed\n',
                         tools.read_file('a.c', binary=False))
        self.assertEqual(self.first + self.other + self.cherry,
                         self._history())
        self.assertIn('cherry: dropping 1 local commit(s) which ci/cherry '
                      'supersedes', err.getvalue())

    def test_remote_ahead_only(self):
        """Test that a local branch which is just behind is brought up"""
        _git(self.repo, 'branch', '-f', 'cherry', 'cherry~2')
        with terminal.capture() as (_, err):
            control.checkout_mr_branch('ci', 'cherry')
        self.assertEqual(['Change a.c', 'Initial'], self._log())
        self.assertNotIn('dropping', err.getvalue())

    def test_cannot_carry_over(self):
        """Test that a history entry which cannot be carried over is left"""
        self._push_fix()
        with mock.patch.object(control, 'run_git_union',
                               side_effect=command.CommandExc('pick', None)), \
                terminal.capture() as (_, err):
            control.checkout_mr_branch('ci', 'cherry')
        self.assertEqual(['Change a.c', 'Record other', 'Initial'],
                         self._log())
        self.assertIn('cannot carry over history commit', err.getvalue())

    def test_no_local_branch(self):
        """Test that a branch which is only on the remote is checked out"""
        _git(self.repo, 'branch', '-D', 'cherry')
        control.checkout_mr_branch('ci', 'cherry')
        self.assertEqual('cherry', _git(self.repo, 'branch', '--show-current'))
        self.assertEqual(['Change a.c', 'Initial'], self._log())

    def test_no_remote_branch(self):
        """Test that a branch which is not pushed is checked out as is"""
        _git(self.repo, 'update-ref', '-d', 'refs/remotes/ci/cherry')
        control.checkout_mr_branch('ci', 'cherry')
        self.assertEqual(['Record cherry', 'Change a.c', 'Initial'],
                         self._log())


class TestExtern(unittest.TestCase):
    """Tests for porting changes to external projects"""

    def setUp(self):
        """Set up a U-Boot repo and a clone of an external project"""
        self.test_dir = tempfile.mkdtemp()
        self.orig_dir = os.getcwd()

        # A U-Boot tree with binman in it and some upstream commits
        self.uboot = os.path.join(self.test_dir, 'u-boot')
        _git_init(self.uboot)
        self._write(self.uboot, 'tools/binman/foo.py', 'line1\nline2\n')
        self._write(self.uboot, 'README', 'readme\n')
        self._commit(self.uboot, 'Initial')
        self._write(self.uboot, 'tools/binman/foo.py',
                    'line1\nline2 changed\n')
        self.binman_only = self._commit(self.uboot, 'binman: Change foo')
        self._write(self.uboot, 'tools/binman/foo.py',
                    'line1\nline2 changed\nline3\n')
        self._write(self.uboot, 'README', 'readme\nmore\n')
        self.both = self._commit(self.uboot, 'binman: Add line3 and doc')
        self._write(self.uboot, 'README', 'readme\nmore\nagain\n')
        self.other = self._commit(self.uboot, 'doc: Expand the README')

        # The external project, with binman's files under binman/, a clone of
        # it and a bare repo standing in for GitHub
        self.remote = os.path.join(self.test_dir, 'binman.git')
        _git_init(self.remote, bare=True)
        self.repo = os.path.join(self.test_dir, 'binman')
        _git_init(self.repo)
        self._write(self.repo, 'binman/foo.py', 'line1\nline2\n')
        self._commit(self.repo, 'Initial')
        _git(self.repo, 'remote', 'add', 'origin', self.remote)
        _git(self.repo, 'push', '-q', 'origin', 'master')

        self.proj = extern.Project('binman', 'tools/binman', self.repo,
                                   'binman', 'origin', 'master')
        os.chdir(self.uboot)

        # Show info messages, which some tests check
        tout.init(tout.INFO)

    def tearDown(self):
        """Clean up the repos"""
        os.chdir(self.orig_dir)
        shutil.rmtree(self.test_dir)

    @staticmethod
    def _write(repo, fname, data):
        """Write a file in a repo, creating its directory as needed"""
        path = os.path.join(repo, fname)
        os.makedirs(os.path.dirname(path), exist_ok=True)
        tools.write_file(path, data, binary=False)

    @staticmethod
    def _commit(repo, subject):
        """Commit everything in a repo, returning a CommitInfo"""
        _git(repo, 'add', '-A')
        _git(repo, 'commit', '-q', '-m', subject)
        chash = _git(repo, 'rev-parse', 'HEAD')
        return control.CommitInfo(chash, chash[:11], subject, 'Test')

    def _config(self, text):
        """Write a config file and return its path"""
        fname = os.path.join(self.test_dir, 'pickman.conf')
        tools.write_file(fname, text, binary=False)
        return fname

    def test_get_projects(self):
        """Test reading the external projects from the config file"""
        self.assertEqual([], extern.get_projects('/nonexistent/file'))
        fname = self._config(
            '[gitlab]\ntoken = abc\n\n'
            '[external:buildman]\npath = tools/buildman/\n'
            'repo = ~/dev/buildman\ndest =\nremote = gh\nbranch = main\n\n'
            '[external:binman]\npath = tools/binman\nrepo = /src/binman\n')
        self.assertEqual([
            extern.Project('binman', 'tools/binman', '/src/binman', 'binman',
                           'origin', 'master'),
            extern.Project('buildman', 'tools/buildman',
                           os.path.expanduser('~/dev/buildman'), '', 'gh',
                           'main')], extern.get_projects(fname))

        # The standard config file is used by default, which the tests point
        # at a file which does not exist
        self.assertEqual([], extern.get_projects())

    def test_get_projects_missing(self):
        """Test a project without the required settings"""
        fname = self._config('[external:binman]\npath = tools/binman\n')
        with self.assertRaises(ValueError) as exc:
            extern.get_projects(fname)
        self.assertIn("'external:binman' needs 'path' and 'repo'",
                      str(exc.exception))

    def test_is_under(self):
        """Test checking whether a file is within a directory"""
        self.assertTrue(extern.is_under('tools/binman', 'tools/binman'))
        self.assertTrue(extern.is_under('tools/binman/a/b.py',
                                        'tools/binman'))
        self.assertFalse(extern.is_under('tools/binmanx/a.py',
                                         'tools/binman'))
        self.assertFalse(extern.is_under('tools/a.py', 'tools/binman'))

    def test_changed_files(self):
        """Test listing the files changed by a commit"""
        self.assertEqual(['README', 'tools/binman/foo.py'],
                         extern.changed_files(self.both.hash))

        # A merge commit changes nothing itself
        _git(self.uboot, 'checkout', '-q', '-b', 'side', 'HEAD~1')
        self._write(self.uboot, 'side', 'side\n')
        self._commit(self.uboot, 'Side')
        _git(self.uboot, 'checkout', '-q', 'master')
        _git(self.uboot, 'merge', '-q', '--no-edit', 'side')
        self.assertEqual([], extern.changed_files(
            _git(self.uboot, 'rev-parse', 'HEAD')))

    def test_split_commits(self):
        """Test working out which commits change which projects"""
        commits = [self.binman_only, self.both, self.other]
        by_project, tree_needed = extern.split_commits(commits, [self.proj])
        self.assertEqual({'binman': [self.binman_only, self.both]},
                         by_project)
        self.assertTrue(tree_needed)

        by_project, tree_needed = extern.split_commits([self.binman_only],
                                                       [self.proj])
        self.assertEqual({'binman': [self.binman_only]}, by_project)
        self.assertFalse(tree_needed)

    def test_find_unconfigured(self):
        """Test finding changes to moved-out tools which are not set up"""
        commits = [self.binman_only, self.both, self.other]
        self.assertEqual(['binman'], extern.find_unconfigured(commits, []))
        self.assertEqual([], extern.find_unconfigured(commits, [self.proj]))
        self.assertEqual([], extern.find_unconfigured([self.other], []))

        # With no config file, no tool is set up
        self.assertEqual(['binman'], extern.find_unconfigured(commits))

    def test_port_no_projects(self):
        """Test porting when no external projects are configured"""
        self.assertEqual(extern.PortResult(True, [], [], True, {}),
                         extern.port_commits([self.both], 'cherry-x', 'us',
                                             False, []))

    def test_port_no_changes(self):
        """Test porting commits which do not change any project"""
        with terminal.capture():
            result = extern.port_commits([self.other], 'cherry-x', 'us',
                                         False, [self.proj])
        self.assertEqual(extern.PortResult(True, [], [], True, {}), result)
        self.assertEqual('', _git(self.repo, 'branch', '--list', 'cherry-x'))

    def test_port_local(self):
        """Test porting commits to a project without pushing"""
        commits = [self.binman_only, self.both, self.other]
        with terminal.capture() as (stdout, _):
            result = extern.port_commits(commits, 'cherry-abc', 'us', False,
                                         [self.proj])
        self.assertEqual(
            extern.PortResult(True, [], ['tools/binman'], True, {}), result)
        self.assertIn('Branch cherry-abc is ready', stdout.getvalue())

        # Both commits are applied, with only their binman changes, in
        # binman/
        self.assertEqual(
            ['binman: Add line3 and doc', 'binman: Change foo', 'Initial'],
            _git(self.repo, 'log', '--format=%s', 'cherry-abc').splitlines())
        self.assertEqual('line1\nline2 changed\nline3',
                         _git(self.repo, 'show', 'cherry-abc:binman/foo.py'))
        self.assertEqual('binman/foo.py', _git(
            self.repo, 'diff-tree', '--no-commit-id', '--name-only', '-r',
            'cherry-abc'))

        # The clone's own checkout is untouched and the worktree is gone
        self.assertEqual('master', _git(self.repo, 'rev-parse',
                                        '--abbrev-ref', 'HEAD'))
        self.assertEqual(1, len(_git(self.repo, 'worktree',
                                     'list').splitlines()))

    def test_port_top_level(self):
        """Test porting to a project which has the files at the top level"""
        _git(self.repo, 'mv', 'binman/foo.py', 'foo.py')
        _git(self.repo, 'commit', '-q', '-m', 'Move to the top level')
        _git(self.repo, 'push', '-q', 'origin', 'master')
        proj = self.proj._replace(dest='')
        with terminal.capture():
            result = extern.port_commits([self.binman_only], 'cherry-top',
                                         'us', False, [proj])
        self.assertTrue(result.ok)
        self.assertFalse(result.tree_needed)
        self.assertEqual('line1\nline2 changed',
                         _git(self.repo, 'show', 'cherry-top:foo.py'))

    def test_port_push(self):
        """Test porting commits and opening a pull request"""
        url = 'https://github.com/test/binman/pull/1'
        with mock.patch.object(extern, 'create_pr',
                               return_value=url) as mock_pr:
            with terminal.capture():
                result = extern.port_commits([self.binman_only], 'cherry-p',
                                             'us', True, [self.proj])
        self.assertEqual(extern.PortResult(True, [url], ['tools/binman'],
                                           False, {}), result)
        self.assertEqual(_git(self.repo, 'rev-parse', 'cherry-p'),
                         _git(self.remote, 'rev-parse', 'cherry-p'))
        args = mock_pr.call_args[0]
        self.assertFalse(mock_pr.call_args[1]['draft'])
        self.assertEqual('cherry-p', args[2])
        self.assertEqual('[pickman] binman: Change foo', args[3])
        self.assertIn(f'- {self.binman_only.chash} binman: Change foo',
                      args[4])

    def test_port_push_pr_fails(self):
        """Test failing to open a pull request"""
        with mock.patch.object(extern, 'create_pr', return_value=None):
            with terminal.capture():
                result = extern.port_commits([self.binman_only], 'cherry-f',
                                             'us', True, [self.proj])
        self.assertFalse(result.ok)
        self.assertEqual([], result.urls)

    def test_port_no_repo(self):
        """Test porting to a project whose clone does not exist"""
        proj = self.proj._replace(repo='/nonexistent/binman')
        with terminal.capture() as (_, stderr):
            result = extern.port_commits([self.binman_only], 'cherry-x',
                                         'us', False, [proj])
        self.assertFalse(result.ok)
        self.assertIn('No repository at /nonexistent/binman',
                      stderr.getvalue())

    def _make_conflict(self):
        """Change the project so that the upstream change does not apply"""
        self._write(self.repo, 'binman/foo.py', 'lineX\nline2\n')
        self._commit(self.repo, 'Diverge')
        _git(self.repo, 'push', '-q', 'origin', 'master')

    def test_port_conflict_resolved(self):
        """Test the agent resolving a patch which does not apply"""
        self._make_conflict()

        def resolve(_proj, _commit, patch_file, worktree):
            self.assertTrue(os.path.exists(patch_file))
            _git(worktree, 'am', '--skip')

        with mock.patch.object(extern.agent, 'resolve_external_conflict',
                               side_effect=resolve) as mock_agent:
            with terminal.capture() as (stdout, _):
                result = extern.port_commits([self.binman_only], 'cherry-c',
                                             'us', False, [self.proj])
        self.assertTrue(result.ok)
        self.assertEqual(1, mock_agent.call_count)
        self.assertIn('does not apply cleanly', stdout.getvalue())

    def test_port_conflict_unresolved(self):
        """Test the agent failing to resolve a patch which does not apply"""
        self._make_conflict()
        with mock.patch.object(extern.agent, 'resolve_external_conflict'):
            with terminal.capture() as (_, stderr):
                result = extern.port_commits([self.binman_only], 'cherry-u',
                                             'us', False, [self.proj])
        self.assertFalse(result.ok)
        self.assertIn('Could not apply', stderr.getvalue())

        # The worktree is cleaned up, leaving no 'git am' behind
        self.assertEqual(1, len(_git(self.repo, 'worktree',
                                     'list').splitlines()))

    def test_create_pr(self):
        """Test creating a pull request"""
        url = 'https://github.com/test/binman/pull/2'
        ok = command.CommandResult(stdout=f'Creating...\n{url}\n',
                                   return_code=0)
        with mock.patch.object(extern.command, 'run_one',
                               return_value=ok) as mock_run:
            self.assertEqual(url, extern.create_pr(
                self.proj, self.repo, 'cherry-x', 'title', 'body'))
        cmd = mock_run.call_args[0]
        self.assertEqual(('gh', 'pr', 'create', '--base', 'master', '--head',
                          'cherry-x', '--title', 'title', '--body', 'body'),
                         cmd)
        self.assertEqual(self.repo, mock_run.call_args[1]['cwd'])

    def test_create_pr_draft(self):
        """Test creating a pull request as a draft"""
        ok = command.CommandResult(stdout='url\n', return_code=0)
        with mock.patch.object(extern.command, 'run_one',
                               return_value=ok) as mock_run:
            extern.create_pr(self.proj, self.repo, 'cherry-x', 'title',
                             'body', draft=True)
        self.assertEqual('--draft', mock_run.call_args[0][-1])

    def _add_dtoc(self):
        """Add dtoc to the U-Boot tree, along with a project for it

        Binman's project then requires dtoc's package

        Returns:
            Project: The dtoc project
        """
        self._write(self.uboot, 'tools/dtoc/fdt.py', 'fdt1\n')
        self._commit(self.uboot, 'Add dtoc')

        remote = os.path.join(self.test_dir, 'dtoc.git')
        _git_init(remote, bare=True)
        repo = os.path.join(self.test_dir, 'dtoc')
        _git_init(repo)
        self._write(repo, 'dtoc/fdt.py', 'fdt1\n')
        self._write(repo, 'pyproject.toml', '[project]\nname = "dtoc"\n')
        self._commit(repo, 'Initial')
        _git(repo, 'remote', 'add', 'origin', remote)
        _git(repo, 'push', '-q', 'origin', 'master')
        _git(repo, 'fetch', '-q', 'origin')

        self._write(self.repo, 'requirements.txt', '# Pins\ndtoc==0.1.0\n')
        self._commit(self.repo, 'Use dtoc')
        _git(self.repo, 'push', '-q', 'origin', 'master')
        _git(self.repo, 'fetch', '-q', 'origin')
        return extern.Project('dtoc', 'tools/dtoc', repo, 'dtoc', 'origin',
                              'master')

    def test_norm_package(self):
        """Test normalising a Python package name"""
        self.assertEqual('u-boot-pylib', extern.norm_package('U_Boot.pylib'))
        self.assertEqual('u-boot-pylib', extern.norm_package('u-boot--pylib'))
        self.assertEqual('dtoc', extern.norm_package('dtoc'))

    def test_package_name(self):
        """Test finding the package which a project provides"""
        dtoc = self._add_dtoc()
        self.assertEqual('dtoc', extern.package_name(dtoc))

        # Without a pyproject.toml, the project's name is used
        self.assertEqual('binman', extern.package_name(self.proj))

        # The name is normalised
        self._write(self.repo, 'pyproject.toml',
                    '[project]\nname = "Binary_Manager"\n')
        self._commit(self.repo, 'Package')
        _git(self.repo, 'push', '-q', 'origin', 'master')
        _git(self.repo, 'fetch', '-q', 'origin')
        self.assertEqual('binary-manager', extern.package_name(self.proj))

        # Neither a broken file, a file without a name nor a missing clone
        # gives a name
        for text in ['[project\n', '[tool]\nname = "x"\n']:
            self._write(self.repo, 'pyproject.toml', text)
            self._commit(self.repo, 'Change')
            _git(self.repo, 'push', '-q', 'origin', 'master')
            _git(self.repo, 'fetch', '-q', 'origin')
            self.assertEqual('binman', extern.package_name(self.proj), text)
        proj = self.proj._replace(repo='/nonexistent/binman')
        self.assertEqual('binman', extern.package_name(proj))

    def test_required_packages(self):
        """Test finding the packages which a project requires"""
        self.assertEqual(set(), extern.required_packages(self.proj))
        self._write(self.repo, 'requirements.txt',
                    '# Pins\n-r other.txt\n\nDtoc==0.1.0\n'
                    'U_Boot.pylib >= 0.1 ; python_version > "3"\n'
                    'pyelftools\n')
        self._commit(self.repo, 'Pins')
        _git(self.repo, 'push', '-q', 'origin', 'master')
        _git(self.repo, 'fetch', '-q', 'origin')
        self.assertEqual({'dtoc', 'u-boot-pylib', 'pyelftools'},
                         extern.required_packages(self.proj))

    def test_find_depends(self):
        """Test working out which projects depend on which others"""
        dtoc = self._add_dtoc()
        self.assertEqual({'binman': ['dtoc']},
                         extern.find_depends([self.proj, dtoc]))

        # A project which is not in the list is not a dependency
        self.assertEqual({}, extern.find_depends([self.proj]))

        # Nor is a project which requires its own package
        self._write(self.repo, 'pyproject.toml',
                    '[project]\nname = "dtoc"\n')
        self._commit(self.repo, 'Rename')
        _git(self.repo, 'push', '-q', 'origin', 'master')
        _git(self.repo, 'fetch', '-q', 'origin')
        self.assertEqual({}, extern.find_depends([self.proj]))

    def test_order_projects(self):
        """Test putting projects after the ones they depend on"""
        first = self.proj._replace(name='a')
        second = self.proj._replace(name='b')
        third = self.proj._replace(name='c')
        projects = [first, second, third]
        self.assertEqual(projects, extern.order_projects(projects, {}))
        self.assertEqual(
            [second, third, first],
            extern.order_projects(projects, {'a': ['b', 'c'], 'c': ['b']}))

        # Projects in a loop keep the order given, after the others
        self.assertEqual(
            [third, first, second],
            extern.order_projects(projects, {'a': ['b'], 'b': ['a']}))

    def test_format_needs(self):
        """Test describing what a pull request needs before merging"""
        url = 'https://github.com/test/dtoc/pull/1'
        text = extern.format_needs(self.proj, [('dtoc', url)])
        self.assertIn(f'changes to dtoc ({url}) from the same commits',
                      text)
        self.assertIn('binman uses dtoc from a release', text)
        self.assertIn('release dtoc and update the requirement', text)

        text = extern.format_needs(self.proj, [('dtoc', None), ('fdt', None)])
        self.assertIn('changes to dtoc and fdt from the same commits', text)

    def test_port_depends(self):
        """Test porting to a project and to another which depends on it"""
        dtoc = self._add_dtoc()
        self._write(self.uboot, 'tools/binman/ftest.py', 'test\n')
        self._write(self.uboot, 'tools/dtoc/fdt.py', 'fdt1\nfix\n')
        commit = self._commit(self.uboot, 'fdt: Fix templates')

        urls = {self.repo: 'https://github.com/test/binman/pull/2',
                dtoc.repo: 'https://github.com/test/dtoc/pull/1'}
        calls = []

        def create(proj, *args, draft):
            calls.append((proj.name, args[3], draft))
            return urls[proj.repo]

        with mock.patch.object(extern, 'create_pr', side_effect=create):
            with terminal.capture() as (_, stderr):
                result = extern.port_commits([commit], 'cherry-d', 'us', True,
                                             [self.proj, dtoc])
        binman_url = urls[self.repo]
        dtoc_url = urls[dtoc.repo]
        self.assertEqual(
            extern.PortResult(True, [dtoc_url, binman_url],
                              ['tools/binman', 'tools/dtoc'], False,
                              {binman_url: ['dtoc']}), result)

        # dtoc goes first, then binman as a draft which links to it
        self.assertEqual(['dtoc', 'binman'], [name for name, _, _ in calls])
        self.assertFalse(calls[0][2])
        self.assertNotIn('This needs', calls[0][1])
        self.assertTrue(calls[1][2])
        self.assertIn(f'\n\nThis needs the changes to dtoc ({dtoc_url})',
                      calls[1][1])
        self.assertIn('binman: This needs a release of dtoc',
                      stderr.getvalue())

        # Without pushing, there is still a warning
        with terminal.capture() as (_, stderr):
            result = extern.port_commits([commit], 'cherry-l', 'us', False,
                                         [self.proj, dtoc])
        self.assertTrue(result.ok)
        self.assertEqual({}, result.waiting)
        self.assertIn('binman: This needs a release of dtoc',
                      stderr.getvalue())

        # A change to binman alone does not need dtoc
        with mock.patch.object(extern, 'create_pr', side_effect=create):
            with terminal.capture():
                result = extern.port_commits([self.binman_only], 'cherry-b',
                                             'us', True, [self.proj, dtoc])
        self.assertEqual({}, result.waiting)
        self.assertFalse(calls[-1][2])

    def test_create_pr_exists(self):
        """Test finding a pull request which already exists"""
        url = 'https://github.com/test/binman/pull/3'
        fail = command.CommandResult(stderr='already exists', return_code=1)
        found = command.CommandResult(stdout=f'{url}\n', return_code=0)
        with mock.patch.object(extern.command, 'run_one',
                               side_effect=[fail, found]):
            self.assertEqual(url, extern.create_pr(
                self.proj, self.repo, 'cherry-x', 'title', 'body'))

    def test_create_pr_fails(self):
        """Test failing to create or find a pull request"""
        fail = command.CommandResult(stderr='no auth', return_code=1)
        with mock.patch.object(extern.command, 'run_one', return_value=fail):
            with terminal.capture() as (_, stderr):
                self.assertIsNone(extern.create_pr(
                    self.proj, self.repo, 'cherry-x', 'title', 'body'))
        self.assertIn('Could not create a pull request for cherry-x',
                      stderr.getvalue())

    def test_github_repo(self):
        """Test finding the GitHub repository of a remote URL"""
        for url in ['git@github.com:owner/repo.git',
                    'git@github.com:owner/repo',
                    'https://github.com/owner/repo.git',
                    'https://github.com/owner/repo/',
                    'ssh://git@github.com/owner/repo.git']:
            self.assertEqual('owner/repo', extern.github_repo(url), url)
        for url in ['git@gitlab.com:owner/repo.git', self.remote,
                    'https://github.com/owner']:
            self.assertIsNone(extern.github_repo(url), url)

    def test_check_gh(self):
        """Test checking that gh is installed and logged in"""
        ok = command.CommandResult(return_code=0)
        with mock.patch.object(extern.command, 'run_one',
                               return_value=ok) as mock_run:
            self.assertIsNone(extern.check_gh())
        self.assertEqual(('gh', 'auth', 'status'), mock_run.call_args[0])

        fail = command.CommandResult(stderr='not logged in', return_code=1)
        with mock.patch.object(extern.command, 'run_one', return_value=fail):
            self.assertIn('gh auth login', extern.check_gh())

        missing = command.CommandResult(return_code=255,
                                        exception=OSError('No such file'))
        with mock.patch.object(extern.command, 'run_one',
                               return_value=missing):
            self.assertIn('not installed', extern.check_gh())

    def test_check_project_local(self):
        """Test checking a project with a real clone and a local remote"""
        self.assertEqual([f'{self.remote} is not a GitHub repository'],
                         extern.check_project(self.proj))
        self.assertEqual(
            [f"Cannot fetch branch 'main' from {self.remote}",
             f'{self.remote} is not a GitHub repository'],
            extern.check_project(self.proj._replace(branch='main')))
        self.assertEqual([f"{self.repo} has no remote 'us'"],
                         extern.check_project(self.proj._replace(remote='us')))
        self.assertEqual(['No repository at /nonexistent/binman'],
                         extern.check_project(
                             self.proj._replace(repo='/nonexistent/binman')))

    def _check_github(self, gh_ok=True, **results):
        """Check a project whose remote is on GitHub, with git and gh mocked

        Args:
            gh_ok (bool): Value to pass to check_project()
            results (dict): Results to return, overriding the defaults, keyed
                by 'fetch' for 'git ls-remote', 'api' for 'gh api' and 'view'
                for 'gh repo view'

        Returns:
            tuple: (list of str, list of tuple) giving the problems found and
                the arguments of each gh command
        """
        res = {
            'remote': command.CommandResult(
                stdout='git@github.com:test/binman.git\n'),
            'ls-remote': command.CommandResult(stdout='abc\trefs/heads/x\n'),
            'api': command.CommandResult(stdout='true\n'),
            'repo': command.CommandResult(stdout='test/binman\n'),
        }
        res.update({{'fetch': 'ls-remote', 'view': 'repo'}.get(key, key): val
                    for key, val in results.items()})
        gh_calls = []

        def fake_git(_repo, *args, raise_on_error=True):
            del raise_on_error
            return res[args[0]]

        def fake_gh(*args, cwd=None):
            gh_calls.append((args, cwd))
            return res[args[0]]

        with mock.patch.object(extern, '_git', side_effect=fake_git), \
             mock.patch.object(extern, '_gh', side_effect=fake_gh):
            return extern.check_project(self.proj, gh_ok), gh_calls

    def test_check_project_github(self):
        """Test checking a project on GitHub which pickman can use"""
        problems, calls = self._check_github()
        self.assertEqual([], problems)
        self.assertEqual(
            [(('api', 'repos/test/binman', '--jq', '.permissions.push'),
              None),
             (('repo', 'view', '--json', 'nameWithOwner', '--jq',
               '.nameWithOwner'), self.repo)], calls)

        # Without gh, only the clone and its remote are checked
        self.assertEqual(([], []), self._check_github(gh_ok=False))

    def test_check_project_github_problems(self):
        """Test the problems found with a project on GitHub"""
        fail = command.CommandResult(stderr='HTTP 404: Not Found\nmore\n',
                                     return_code=1)
        problems, _ = self._check_github(fetch=fail, api=fail, view=fail)
        fix = f"run 'gh repo set-default test/binman' in {self.repo}"
        self.assertEqual(
            ["Cannot fetch branch 'master' from "
             'git@github.com:test/binman.git',
             'Cannot read test/binman with gh: HTTP 404: Not Found',
             'gh cannot tell which repository to open pull requests in '
             f'(HTTP 404: Not Found): {fix}'], problems)

        problems, _ = self._check_github(
            api=command.CommandResult(stdout='false\n'),
            view=command.CommandResult(stdout='other/binman\n'))
        self.assertEqual(
            ['The gh user cannot push to test/binman',
             f'gh would open pull requests in other/binman, not test/binman: '
             f'{fix}'], problems)

        # A failure with no message still says something
        problems, _ = self._check_github(
            api=command.CommandResult(return_code=1),
            view=command.CommandResult(stdout='TEST/Binman\n'))
        self.assertEqual(['Cannot read test/binman with gh: unknown error'],
                         problems)

    def test_check_commits(self):
        """Test checking the projects which some commits change"""
        self.assertEqual([], extern.check_commits([self.binman_only], []))
        self.assertEqual([], extern.check_commits([self.other], [self.proj]))
        self.assertEqual([], extern.check_commits([self.binman_only]))

        with mock.patch.object(extern, 'check_gh', return_value=None):
            self.assertEqual(
                [f'binman: {self.remote} is not a GitHub repository'],
                extern.check_commits([self.both], [self.proj]))
        with mock.patch.object(extern, 'check_gh', return_value='no gh'), \
             mock.patch.object(extern, 'check_project',
                               return_value=[]) as mock_check:
            self.assertEqual(['no gh'], extern.check_commits([self.both],
                                                             [self.proj]))
        mock_check.assert_called_once_with(self.proj, False)

    def _check_external(self, config):
        """Run the check-external command with a config file

        Args:
            config (str): Contents of the config file

        Returns:
            tuple: (int, str, str) giving the return code, stdout and stderr
        """
        fname = self._config(config)
        with mock.patch.object(gitlab, 'CONFIG_FILE', fname), \
             terminal.capture() as (stdout, stderr):
            ret = control.do_check_external(argparse.Namespace(), None)
        return ret, stdout.getvalue(), stderr.getvalue()

    def test_do_check_external(self):
        """Test the check-external command"""
        sections = ''.join(f'[external:{name}]\npath = {path}\n'
                           f'repo = {self.repo}\n'
                           for name, path in extern.MOVED_OUT.items())
        with mock.patch.object(extern, 'check_gh', return_value=None), \
             mock.patch.object(extern, 'check_project', return_value=[]):
            ret, out, err = self._check_external(sections)
        self.assertEqual(0, ret)
        self.assertEqual('', err)
        self.assertIn(f'binman: OK, using {self.repo} and origin/master', out)

        # A problem with one project, and a tool with no section
        def check(proj, gh_ok):
            self.assertTrue(gh_ok)
            return ['No push'] if proj.name == 'binman' else []

        config = (f'[external:binman]\npath = tools/binman\n'
                  f'repo = {self.repo}\n')
        with mock.patch.object(extern, 'check_gh', return_value=None), \
             mock.patch.object(extern, 'check_project', side_effect=check):
            ret, out, err = self._check_external(config)
        self.assertEqual(1, ret)
        self.assertIn('binman: No push', err)
        self.assertIn('buildman: No [external:buildman] section', err)
        self.assertNotIn('binman: OK', out)

        # Without gh, problems with the clone are still reported
        with mock.patch.object(extern, 'check_gh', return_value='no gh'), \
             mock.patch.object(extern, 'check_project', return_value=[]):
            ret, out, err = self._check_external(sections)
        self.assertEqual(1, ret)
        self.assertEqual('no gh\n', err)
        self.assertEqual('', out)

    def test_do_check_external_no_projects(self):
        """Test the check-external command without any projects"""
        with mock.patch.object(extern, 'MOVED_OUT', {}):
            self.assertEqual((0, '', ''), self._check_external(''))
        ret, _, err = self._check_external('')
        self.assertEqual(1, ret)
        self.assertIn('dtoc: No [external:dtoc] section', err)

        ret, _, err = self._check_external('[external:binman]\n')
        self.assertEqual(1, ret)
        self.assertIn("needs 'path' and 'repo' settings", err)

    def test_port_reads_config(self):
        """Test that porting reads the projects from the config file"""
        fname = self._config(f'[external:binman]\npath = tools/binman\n'
                             f'repo = {self.repo}\n')
        with mock.patch.object(gitlab, 'CONFIG_FILE', fname):
            with terminal.capture():
                result = extern.port_commits([self.binman_only], 'cherry-r',
                                             'us', False)
        self.assertEqual(['tools/binman'], result.paths)



class TestSplitcfg(unittest.TestCase):
    """Tests for adapting picked commits to a split config"""

    def test_is_split(self):
        """Test detecting a split config from kconfig.h"""
        self.assertFalse(splitcfg.is_split(
            '#define CONFIG_IS_ENABLED(option, ...)\t\\\n'))
        self.assertTrue(splitcfg.is_split('#define IS_ENABLED(option)\n'))

    def test_paths(self):
        """Test deciding which files to check and convert"""
        self.assertTrue(splitcfg.skip_path('tools/qconfig.py'))
        self.assertTrue(splitcfg.skip_path('tools/pickman/control.py'))
        self.assertFalse(splitcfg.skip_path('tools/mkimage.c'))
        self.assertTrue(splitcfg.is_code('drivers/core/device.c'))
        self.assertTrue(splitcfg.is_code('drivers/Makefile'))
        self.assertTrue(splitcfg.is_code('scripts/Makefile.xpl'))
        self.assertTrue(splitcfg.is_code('arch/arm/config.mk'))
        self.assertFalse(splitcfg.is_code('doc/develop/spl.rst'))

    def test_parse_added(self):
        """Test finding the lines added by a diff"""
        diff = '\n'.join([
            'diff --git a/a.c b/a.c',
            '--- a/a.c',
            '+++ b/a.c',
            '@@ -10,0 +11,2 @@ int f(void)',
            '+one',
            '+two',
            '@@ -20 +22 @@',
            '-old',
            '+new',
            ' context',
            '+after',
            'diff --git a/gone.c b/gone.c',
            '--- a/gone.c',
            '+++ /dev/null',
            '@@ -1 +0,0 @@',
            '-gone',
        ])
        self.assertEqual(
            [('a.c', 11, 'one'), ('a.c', 12, 'two'), ('a.c', 22, 'new'),
             ('a.c', 24, 'after')],
            splitcfg.parse_added(diff))

    def test_find(self):
        """Test finding old-style constructs"""
        added = [
            ('a.c', 1, 'if (CONFIG_IS_ENABLED(FOO) && CONFIG_VAL(BAR))'),
            ('a.c', 2, 'x = CONFIG_IF_ENABLED_INT(CONFIG_A, B);'),
            ('a.c', 3, 'y = config_opt_enabled(CONFIG_C, 1, 2);'),
            ('a.c', 4, 'z = config_opt_enabled(var, 1, 2);'),
            ('Makefile', 5, 'obj-$(CONFIG_$(PHASE_)D) += d.o'),
            ('tools/qconfig.py', 6, 'CONFIG_IS_ENABLED(E)'),
            ('a.c', 7, 'if (IS_ENABLED(CONFIG_F))'),
        ]
        found = splitcfg.find(added)
        self.assertEqual(
            [('a.c', 1, 'CONFIG_IS_ENABLED()', 'FOO'),
             ('a.c', 1, 'CONFIG_VAL()', 'BAR'),
             ('a.c', 2, 'CONFIG_IF_ENABLED_INT()', 'A'),
             ('a.c', 3, 'config_opt_enabled()', 'C'),
             ('a.c', 4, 'config_opt_enabled()', None),
             ('Makefile', 5, 'CONFIG_$(PHASE_)', 'D')],
            [(item.path, item.line, item.kind, item.option)
             for item in found])

    def test_renamed(self):
        """Test finding the options renamed with the PPL_ prefix"""
        self.assertEqual({'TEXT_BASE'}, splitcfg.get_renamed(
            'config PPL_TEXT_BASE\nmenuconfig PPL_FOO\nconfig FOO\n'
            'config SPL_TEXT_BASE\n'))

        # An entry for xPL phases only does not define the old name for U-Boot
        # proper, but one with no phases line, or which includes ppl, does
        self.assertEqual({'TEXT_BASE'}, splitcfg.get_renamed(
            'config PPL_TEXT_BASE\nconfig TEXT_BASE\n\tphases spl tpl\n'
            'config TEXT_BASE\n\tphases mon\n'
            'config PPL_FOO\nconfig FOO\n\tphases ppl spl\n'
            'config PPL_BAR\nconfig BAR\n\tphases spl\nconfig BAR\n'))
        self.assertTrue(splitcfg.can_rename('arch/arm/dts/a-u-boot.dtsi'))
        self.assertTrue(splitcfg.can_rename('board/a/Kconfig'))
        self.assertTrue(splitcfg.can_rename('configs/a_defconfig'))
        self.assertTrue(splitcfg.can_rename('board/a/spl.config'))
        self.assertFalse(splitcfg.can_rename('doc/README.a'))

        added = [
            ('a.c', 1, 'p = (void *)CONFIG_TEXT_BASE + CONFIG_SPL_TEXT_BASE;'),
            ('a.c', 2, 'q = CONFIG_TEXT_BASE_END + CONFIG_VAL(TEXT_BASE);'),
            ('board/a/Kconfig', 3, 'config TEXT_BASE'),
            ('board/a/Kconfig', 4, '\thelp CONFIG_TEXT_BASE'),
            ('configs/a_defconfig', 5, 'CONFIG_TEXT_BASE=0x1000'),
            ('doc/a.rst', 6, 'CONFIG_TEXT_BASE'),
        ]
        self.assertEqual(
            [('a.c', 1, splitcfg.RENAMED, 'TEXT_BASE'),
             ('a.c', 2, 'CONFIG_VAL()', 'TEXT_BASE'),
             ('board/a/Kconfig', 3, splitcfg.RENAMED, 'TEXT_BASE'),
             ('configs/a_defconfig', 5, splitcfg.RENAMED, 'TEXT_BASE')],
            [(item.path, item.line, item.kind, item.option)
             for item in splitcfg.find(added, {'TEXT_BASE'})])

        # Nothing is renamed without the PPL_ option
        self.assertEqual([], splitcfg.find(added[2:3]))

    def test_rename(self):
        """Test renaming options on the lines which use the old name"""
        text = ('a = CONFIG_TEXT_BASE;\n'
                'b = CONFIG_VAL(TEXT_BASE);\n'
                'c = CONFIG_TEXT_BASE + CONFIG_TEXT_BASE;\n')
        self.assertEqual(
            'a = CONFIG_PPL_TEXT_BASE;\n'
            'b = CONFIG_TEXT_BASE;\n'
            'c = CONFIG_TEXT_BASE + CONFIG_TEXT_BASE;\n',
            splitcfg.convert('a.c', text, {1: {'TEXT_BASE'}, 9: {'X'}}))
        self.assertEqual(
            'config PPL_TEXT_BASE\n\tdefault 0x1000\n',
            splitcfg.convert('board/a/Kconfig',
                             'config TEXT_BASE\n\tdefault 0x1000\n',
                             {1: {'TEXT_BASE'}}))
        self.assertEqual(
            'CONFIG_PPL_TEXT_BASE=0x1000\n',
            splitcfg.convert('configs/a_defconfig',
                             'CONFIG_TEXT_BASE=0x1000\n',
                             {1: {'TEXT_BASE'}}))
        self.assertEqual('CONFIG_TEXT_BASE\n', splitcfg.convert(
            'doc/a.rst', 'CONFIG_TEXT_BASE\n', {1: {'TEXT_BASE'}}))

    def test_options(self):
        """Test working out which options need 'phases ppl'"""
        prefixes = splitcfg.get_prefixes('')
        variants = splitcfg.get_variants(
            'config SPL_DM_MMC\nmenuconfig TPL_FOO\n  config VPL_BAR\n',
            prefixes)
        self.assertEqual({'DM_MMC', 'FOO', 'BAR'}, variants)

        # The 'phases' line of a choice does not belong to the option before
        phased = splitcfg.get_phased(
            'config ACPIGEN\n\tphases ppl\nconfig UTHREAD\n'
            '\tphases ppl spl\nconfig PLAIN\nchoice\n\tphases ppl spl\n'
            'config IN_CHOICE\n')
        self.assertEqual({'ACPIGEN', 'UTHREAD'}, phased)

        def finding(path, kind, option):
            return splitcfg.Finding(path, 1, kind, option, '')

        found = [
            finding('a.c', 'CONFIG_IS_ENABLED()', 'DM_MMC'),
            finding('a.c', 'CONFIG_IS_ENABLED()', 'ACPIGEN'),
            finding('a.c', 'CONFIG_IS_ENABLED()', 'SPL_X'),
            finding('a.c', 'CONFIG_IS_ENABLED()', 'NEW'),
            finding('Makefile', 'CONFIG_$(PHASE_)', 'MK'),
            finding('a.c', 'CONFIG_VAL()', 'VAL'),
            finding('a.c', 'config_opt_enabled()', None),
            finding('doc/a.rst', 'CONFIG_IS_ENABLED()', 'DOC'),
        ]
        self.assertEqual(['MK', 'NEW'],
                         splitcfg.needs_phases(found, variants, phased,
                                               prefixes))

    def test_prefixes(self):
        """Test reading the Kconfig prefixes from the table of xPL phases"""
        self.assertEqual(('TPL_', 'VPL_', 'SPL_'), splitcfg.get_prefixes(''))
        prefixes = splitcfg.get_prefixes(
            '# Phases\n\ntpl\tbootph-pre-sram\nmpl\tbootph-x\nspl\ty\n')
        self.assertEqual(('TPL_', 'MPL_', 'SPL_'), prefixes)
        regex = splitcfg.kconfig_regex(prefixes)
        self.assertEqual(r'^\s*(menu)?config\s+(TPL_|MPL_|SPL_)', regex)
        self.assertEqual(
            {'FOO', 'BAR'},
            splitcfg.get_variants('config MPL_FOO\nconfig SPL_BAR\n'
                                  'config VPL_BAZ\n', prefixes))

        # An option with the prefix of a new phase is that phase's variant
        found = [splitcfg.Finding('a.c', 1, 'CONFIG_IS_ENABLED()', 'MPL_X',
                                  '')]
        self.assertEqual([], splitcfg.needs_phases(found, set(), set(),
                                                   prefixes))
        self.assertEqual(['MPL_X'], splitcfg.needs_phases(
            found, set(), set(), splitcfg.get_prefixes('')))

    def test_add_phases(self):
        """Test adding 'phases ppl' to an option's Kconfig entries"""
        # The line goes after the type, even if that follows other lines,
        # and in every entry for the option
        text = ('config FOO\n\tbool "Foo"\n\tdepends on BAR\n\n'
                'config FOOD\n\tbool "Food"\n\n'
                'menuconfig FOO\n\tdepends on BAZ\n\tbool \\\n'
                '\t\t"Foo again"\n\thelp\n\t  bool in help\n')
        self.assertEqual(
            'config FOO\n\tbool "Foo"\n\tphases ppl\n\tdepends on BAR\n\n'
            'config FOOD\n\tbool "Food"\n\n'
            'menuconfig FOO\n\tdepends on BAZ\n\tbool \\\n'
            '\t\t"Foo again"\n\tphases ppl\n\thelp\n\t  bool in help\n',
            splitcfg.add_phases(text, 'FOO'))

        # An entry with no type gets the line straight after 'config', and
        # one before the help is not confused by its text
        self.assertEqual(
            'config FOO\n\tphases ppl\n\tdefault y\n\thelp\n\t  bool x\n',
            splitcfg.add_phases(
                'config FOO\n\tdefault y\n\thelp\n\t  bool x\n', 'FOO'))
        self.assertEqual('config BAR\n',
                         splitcfg.add_phases('config BAR\n', 'FOO'))

    def test_convert(self):
        """Test converting old-style constructs"""
        src = '\n'.join([
            '#if CONFIG_IS_ENABLED(FOO)',
            '\tif (CONFIG_IS_ENABLED(CONFIG_BAR, (a), (b)))',
            '\tint v = CONFIG_VAL(SYS_MALLOC_F_LEN);',
            '\tu = CONFIG_IF_ENABLED_INT(BLOBLIST_FIXED, BLOBLIST_ADDR);',
            '\tint device = config_opt_enabled(CONFIG_X,',
            '\t\t\t\t\tCONFIG_X_ID, -1);',
        ])
        expect = '\n'.join([
            '#if IS_ENABLED(CONFIG_FOO)',
            '\tif (IS_ENABLED(CONFIG_BAR, (a), (b)))',
            '\tint v = CONFIG_SYS_MALLOC_F_LEN;',
            '\tu = IF_ENABLED_INT(CONFIG_BLOBLIST_FIXED, '
            'CONFIG_BLOBLIST_ADDR);',
            '\tint device = IS_ENABLED(CONFIG_X,',
            '\t\t\t\t\t(CONFIG_X_ID), (-1));',
        ])
        self.assertEqual(expect, splitcfg.convert('a.c', src))
        self.assertEqual(
            'obj-$(CONFIG_FOO) += foo.o\nobj-$(CONFIG_BAR) += bar/\n',
            splitcfg.convert('drivers/Makefile',
                             'obj-$(CONFIG_$(PHASE_)FOO) += foo.o\n'
                             'obj-$(CONFIG_$(SPL_TPL_)BAR) += bar/\n'))

        # Documentation and tools which parse the macros are left alone
        for path in ['doc/a.rst', 'tools/qconfig.py']:
            self.assertEqual('CONFIG_IS_ENABLED(FOO)',
                             splitcfg.convert(path, 'CONFIG_IS_ENABLED(FOO)'))

    def test_convert_coe(self):
        """Test converting config_opt_enabled() with tricky arguments"""
        self.assertEqual(
            'x = IS_ENABLED(CONFIG_A, (f(1, [2, 3], {4})), ("a,)b\\"c"));',
            splitcfg.convert(
                'a.c',
                'x = config_opt_enabled(CONFIG_A, f(1, [2, 3], {4}), '
                '"a,)b\\"c");'))

        # A call nested in the arguments of another
        self.assertEqual(
            "x = IS_ENABLED(CONFIG_A, ('('), (IS_ENABLED(CONFIG_B, (1), "
            "(2))));",
            splitcfg.convert(
                'a.c',
                "x = config_opt_enabled(CONFIG_A, '(', "
                'config_opt_enabled(CONFIG_B, 1, 2));'))

        # Calls which are not understood are left alone
        for text in ['x = config_opt_enabled(CONFIG_A, 1);',
                     'x = config_opt_enabled(CONFIG_A, 1, 2']:
            self.assertEqual(text, splitcfg.convert('a.c', text))

    def test_format_report(self):
        """Test formatting the report"""
        found = [
            splitcfg.Finding('a.c', 3, 'CONFIG_IS_ENABLED()', 'FOO', ''),
            splitcfg.Finding('a.c', 4, 'config_opt_enabled()', None, ''),
            splitcfg.Finding('doc/a.rst', 5, 'CONFIG_VAL()', 'BAR', ''),
        ]
        self.assertEqual(
            ['a.c:3: CONFIG_IS_ENABLED() FOO',
             'a.c:4: config_opt_enabled()',
             'doc/a.rst:5 (not code, so not converted): CONFIG_VAL() BAR',
             "Only enabled in U-Boot proper upstream, so need 'phases ppl': "
             'FOO'],
            splitcfg.format_report(found, ['FOO']))
        self.assertEqual([], splitcfg.format_report([], []))
        self.assertEqual(
            ['board/a/Kconfig:2: TEXT_BASE is PPL_TEXT_BASE here'],
            splitcfg.format_report([splitcfg.Finding(
                'board/a/Kconfig', 2, splitcfg.RENAMED, 'TEXT_BASE', '')],
                                   []))


class TestSplitPrompt(unittest.TestCase):
    """Tests for the split-config guidance in the cherry-pick prompt"""

    def _prompt(self, split_config):
        """Run the cherry-pick agent and return the prompt it was given"""
        commits = [control.AgentCommit('aaa', 'aaa', 'Some change', None)]
        with mock.patch.object(agent, 'check_available', return_value=True), \
             mock.patch.object(agent, 'ClaudeAgentOptions'), \
             mock.patch.object(agent, 'run_agent_collect',
                               new_callable=mock.AsyncMock,
                               return_value=(True, 'log')) as collect, \
             terminal.capture():
            agent.cherry_pick_commits(commits, 'us/next', 'cherry-aaa',
                                      split_config=split_config)
        return collect.call_args[0][0]

    def test_prompt(self):
        """Test that the guidance is only given for a split config"""
        self.assertIn('pickman split-check -f HEAD~1..HEAD',
                      self._prompt(True))
        self.assertNotIn('split-check', self._prompt(False))


class TestSplitCheck(unittest.TestCase):
    """Tests for the split-check command, using a real git repo"""

    def setUp(self):
        self.test_dir = tempfile.mkdtemp()
        self.orig_dir = os.getcwd()
        os.chdir(self.test_dir)
        for cmd in [['init', '-q'], ['config', 'user.email', 't@t.com'],
                    ['config', 'user.name', 'Test']]:
            subprocess.run(['git'] + cmd, check=True, capture_output=True)
        self._write('include/linux/kconfig.h', '#define IS_ENABLED(x)\n')
        self._write('Kconfig', 'config FOO\n\tbool\nconfig SPL_FOO\n\tbool\n'
                    'config ACPIGEN\n\tbool\n\tphases ppl\n')
        self._write('drivers/Kconfig', 'config BAR\n\tbool "Bar"\n')
        self._commit('base')

    def tearDown(self):
        os.chdir(self.orig_dir)
        shutil.rmtree(self.test_dir)

    @staticmethod
    def _write(path, text):
        """Write a file, creating its directory"""
        if os.path.dirname(path):
            os.makedirs(os.path.dirname(path), exist_ok=True)
        tools.write_file(path, text, binary=False)

    @staticmethod
    def _commit(msg):
        """Commit everything in the working tree"""
        subprocess.run(['git', 'add', '-A'], check=True, capture_output=True)
        subprocess.run(['git', 'commit', '-q', '--allow-empty', '-m', msg],
                       check=True, capture_output=True)

    @staticmethod
    def _run(rng, fix=False):
        """Run split-check, returning the return code and output lines"""
        tout.init(tout.INFO)
        args = argparse.Namespace(range=rng, fix=fix)
        with terminal.capture() as (out, err):
            ret = control.do_split_check(args, None)
        lines = (out.getvalue() + err.getvalue()).splitlines()
        return ret, lines

    def _pick(self):
        """Add a commit which uses the old macros"""
        self._write('drivers/Makefile',
                    'obj-$(CONFIG_$(PHASE_)FOO) += foo.o\n'
                    'obj-$(CONFIG_$(PHASE_)BAR) += bar.o\n')
        self._write('drivers/foo.c', 'int x = CONFIG_IS_ENABLED(FOO);\n')
        self._commit('pick')

    def test_clean(self):
        """Test a range with nothing to adapt"""
        self._write('drivers/foo.c', 'int x = IS_ENABLED(CONFIG_FOO);\n')
        self._commit('pick')
        self.assertEqual((0, []), self._run('HEAD~1..HEAD'))

    def test_report(self):
        """Test reporting what needs adapting"""
        self._pick()
        ret, lines = self._run('HEAD~1..HEAD')
        self.assertEqual(1, ret)
        self.assertEqual(
            ['drivers/Makefile:1: CONFIG_$(PHASE_) FOO',
             'drivers/Makefile:2: CONFIG_$(PHASE_) BAR',
             'drivers/foo.c:1: CONFIG_IS_ENABLED() FOO',
             "Only enabled in U-Boot proper upstream, so need 'phases ppl': "
             'BAR'], lines)

    def test_new_phase(self):
        """Test a tree whose table of xPL phases adds a phase"""
        self._write('scripts/xpl_phases', 'mpl\tbootph-x\nspl\ty\n')
        self._write('Kconfig', 'config BAR\n\tbool\nconfig MPL_BAR\n\tbool\n')
        self._commit('phases')
        self._pick()
        ret, lines = self._run('HEAD~1..HEAD')
        self.assertEqual(1, ret)
        self.assertEqual(
            "Only enabled in U-Boot proper upstream, so need 'phases ppl': "
            'FOO', lines[-1])

    def test_fix(self):
        """Test adapting the working tree"""
        self._pick()
        self._write('doc/a.rst', 'CONFIG_IS_ENABLED(FOO)\n')
        self._commit('doc')
        ret, lines = self._run('HEAD~2', fix=True)
        self.assertEqual(1, ret)
        self.assertIn("note: [pickman] convert to per-phase config macros; "
                      "add 'phases ppl' to BAR", lines)
        self.assertEqual(['doc/a.rst:1 (not code, so not converted): '
                          'CONFIG_IS_ENABLED() FOO'], lines[-1:])
        self.assertEqual('obj-$(CONFIG_FOO) += foo.o\n'
                         'obj-$(CONFIG_BAR) += bar.o\n',
                         tools.read_file('drivers/Makefile', binary=False))
        self.assertEqual('config BAR\n\tbool "Bar"\n\tphases ppl\n',
                         tools.read_file('drivers/Kconfig', binary=False))

    def test_fix_only_phases(self):
        """Test a fix which only adds 'phases ppl'"""
        self._write('drivers/Makefile',
                    'obj-$(CONFIG_$(PHASE_)BAR) += bar.o\n')
        self._commit('pick')
        tools.write_file('drivers/Makefile', 'obj-y += bar.o\n',
                         binary=False)
        ret, lines = self._run('HEAD~1..HEAD', fix=True)
        self.assertEqual(0, ret)
        self.assertIn("note: [pickman] add 'phases ppl' to BAR", lines)
        self.assertEqual('config BAR\n\tbool "Bar"\n\tphases ppl\n',
                         tools.read_file('drivers/Kconfig', binary=False))

    def test_fix_no_entry(self):
        """Test a fix for an option which has no Kconfig entry"""
        self._write('drivers/Makefile',
                    'obj-$(CONFIG_$(PHASE_)NEW) += new.o\n')
        self._commit('pick')
        ret, lines = self._run('HEAD~1..HEAD', fix=True)
        self.assertEqual(1, ret)
        self.assertNotIn("add 'phases ppl'", ' '.join(lines))
        self.assertEqual(
            "Only enabled in U-Boot proper upstream, so need 'phases ppl': "
            'NEW', lines[-1])

    def test_fix_needs_head(self):
        """Test that -f refuses a range which does not end at HEAD"""
        self._pick()
        self._commit('empty')
        ret, lines = self._run('HEAD~2..HEAD~1', fix=True)
        self.assertEqual(1, ret)
        self.assertEqual(['-f needs a range ending at HEAD'], lines)

    def test_fix_missing_file(self):
        """Test a fix where a file has since been deleted"""
        self._pick()
        os.remove('drivers/foo.c')
        ret, _ = self._run('HEAD~1..HEAD', fix=True)
        self.assertEqual(0, ret)

    def test_not_split(self):
        """Test a tree which does not have a split config"""
        self._write('include/linux/kconfig.h',
                    '#define CONFIG_IS_ENABLED(option, ...)\n')
        self._commit('old')
        self._pick()
        self.assertEqual(
            (0, ['The tree does not have a split config']),
            self._run('HEAD~1..HEAD'))
        self.assertEqual('', control.split_note('HEAD~1', 'HEAD'))

    def test_split_note(self):
        """Test the note for the MR description"""
        self.assertEqual('', control.split_note('HEAD', 'HEAD'))
        self._pick()
        with terminal.capture():
            note = control.split_note('HEAD~1', 'HEAD')
        self.assertIn('### Split config\nStill needs adapting:\n', note)
        self.assertIn('- drivers/foo.c:1: CONFIG_IS_ENABLED() FOO\n', note)

    def test_fix_renamed(self):
        """Test renaming an option which this tree gives the PPL_ prefix"""
        self._write('Kconfig', 'config PPL_TEXT_BASE\n\thex\n')
        self._commit('rename')
        self._write('arch/arm/mach-meson/spl.c',
                    'void *f(void)\n{\n'
                    '\treturn (void *)CONFIG_TEXT_BASE + 0x4000000;\n}\n')

        # The pick adds the old option, which must not hide its use
        self._write('board/a/Kconfig', 'config TEXT_BASE\n\tdefault 0x1000\n')
        self._write('doc/a.rst', 'Uses CONFIG_TEXT_BASE\n')
        self._commit('pick')
        self.assertEqual(
            (1, ['arch/arm/mach-meson/spl.c:3: TEXT_BASE is PPL_TEXT_BASE '
                 'here',
                 'board/a/Kconfig:1: TEXT_BASE is PPL_TEXT_BASE here']),
            self._run('HEAD~1..HEAD'))

        ret, lines = self._run('HEAD~1..HEAD', fix=True)
        self.assertEqual(0, ret)
        self.assertIn('note: [pickman] use PPL_TEXT_BASE', lines)
        self.assertIn('CONFIG_PPL_TEXT_BASE + 0x4000000', tools.read_file(
            'arch/arm/mach-meson/spl.c', binary=False))
        self.assertEqual('config PPL_TEXT_BASE\n\tdefault 0x1000\n',
                         tools.read_file('board/a/Kconfig', binary=False))
        self.assertEqual('Uses CONFIG_TEXT_BASE\n',
                         tools.read_file('doc/a.rst', binary=False))

    @staticmethod
    def _git(*args):
        """Run git, returning its output"""
        return subprocess.run(['git'] + list(args), check=True,
                              capture_output=True, text=True).stdout.strip()

    def test_parked_retry(self):
        """Test that a parked commit which now applies is adapted"""
        self._write('Kconfig', 'config FOO\n\tbool\nconfig SPL_FOO\n\tbool\n'
                    'config PPL_TEXT_BASE\n\thex\n')
        self._write('drivers/bar.c', 'int y = IS_ENABLED(CONFIG_FOO);\n')
        self._write('Makefile', 'VERSION = 2026\nPATCHLEVEL = 01\n')
        self._commit('rename')
        self._git('branch', 'target')

        # Upstream, one commit uses the old macro and name, and another
        # changes to a macro, which leaves it with nothing to do here
        self._git('checkout', '-q', '-b', 'up')
        self._write('drivers/foo.c', 'int x = CONFIG_IS_ENABLED(FOO);\n'
                    'void *p = (void *)CONFIG_TEXT_BASE;\n')
        self._commit('Add foo')
        first = self._git('rev-parse', 'HEAD')
        self._write('drivers/bar.c', 'int y = CONFIG_IS_ENABLED(FOO);\n')
        self._commit('Use the macro')
        second = self._git('rev-parse', 'HEAD')
        self._write('drivers/baz.c', 'int z;\n')
        self._commit('Add baz')
        third = self._git('rev-parse', 'HEAD')
        self._git('checkout', '-q', 'target')

        tout.init(tout.INFO)
        try:
            with terminal.capture() as (out, err):
                applied, still, name = control.parked_retry(
                    mock.Mock(), [(1, first, 'Add foo'),
                                  (2, second, 'Use the macro'),
                                  (3, third, 'Add baz')], 'target')
        finally:
            tout.init(tout.WARNING)
        self.assertEqual('', err.getvalue())
        self.assertEqual(3, len(applied))
        self.assertEqual([], still)
        self.assertEqual('parked-retry', name)
        self.assertIn(f'#1 {first[:11]}: [pickman] convert to per-phase '
                      'config macros; use PPL_TEXT_BASE', out.getvalue())

        self.assertEqual('int x = IS_ENABLED(CONFIG_FOO);\n'
                         'void *p = (void *)CONFIG_PPL_TEXT_BASE;',
                         self._git('show', 'parked-retry~2:drivers/foo.c'))
        self.assertEqual(
            f'Add foo\n\n(cherry picked from commit {first})\n\n'
            '[pickman] convert to per-phase config macros; use PPL_TEXT_BASE',
            self._git('log', '-1', '--format=%B', 'parked-retry~2'))

        # The second commit is kept, though it now changes nothing
        self.assertEqual('', self._git('diff', 'parked-retry~2',
                                       'parked-retry~1'))
        self.assertTrue(self._git('log', '-1', '--format=%B',
                                  'parked-retry~1').endswith(
            '\n\n[pickman] convert to per-phase config macros'))

        # The third needs nothing, so is left as it is
        self.assertEqual(f'Add baz\n\n(cherry picked from commit {third})',
                         self._git('log', '-1', '--format=%B',
                                   'parked-retry'))
        self.assertEqual('', control.split_note('target', 'parked-retry'))

    def test_no_kconfig(self):
        """Test a tree with no xPL Kconfig options"""
        os.remove('Kconfig')
        self._commit('no kconfig')
        self._pick()
        ret, lines = self._run('HEAD~1')
        self.assertEqual(1, ret)
        self.assertIn("Only enabled in U-Boot proper upstream, so need 'phases "
                      "ppl': BAR FOO", lines)

if __name__ == '__main__':
    unittest.main()
