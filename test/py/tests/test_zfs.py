# SPDX-License-Identifier:      GPL-2.0+
#
# Copyright 2026 Simon Glass <sjg@chromium.org>

""" Tests for the zfsls and zfsload commands

The tests themselves are C code in test/cmd/zfs.c, since all they need from
Python is a ZFS pool. Nothing in U-Boot writes one, so the host's own tools
make it: a pool on a file vdev with no features enabled, which is the format
U-Boot's reader understands, holding a boot directory in the root dataset, a
child dataset with a file of its own, and a snapshot.

The tools have to agree with the kernel module they talk to, so not every
host can make a pool; where they do not agree the tests skip.
"""

import os
import shutil
import subprocess
import tempfile
import uuid

import pytest

# Size of the file holding the pool. ZFS refuses a vdev smaller than 64MB
POOL_MB = 128

# Contents of /boot/zImage in the root dataset, 14 bytes with the newline
ZIMAGE = 'Hello, world!\n'

# Contents of /vmlinuz in the ROOT dataset, 13 bytes with the newline
VMLINUZ = 'Kernel image\n'


def major_minor(version):
    """Get the feature release out of a ZFS version string

    Args:
        version (str): Version, e.g. '2.2.2-0ubuntu9.5'

    Returns:
        str: The first two components, e.g. '2.2'
    """
    return '.'.join(version.split('-')[0].split('.')[:2])


def why_not_available():
    """Work out whether this host can make a ZFS pool

    The tools and the kernel module must come from the same feature release,
    since the interface between them changes from one release to the next.
    Reading the module's version from sysfs loads nothing, whereas any zpool
    or zfs command opens /dev/zfs and so has the kernel load its own module,
    which is the very thing being checked for.

    Returns:
        str: Reason a pool cannot be made here, or None if it can
    """
    # The tools live in /usr/sbin, which is not always on the PATH; sudo finds
    # them through its own secure_path whether or not this process can
    if not (shutil.which('zpool') or
            shutil.which('zpool', path='/usr/sbin:/sbin')):
        return 'zpool is not installed'
    if not os.path.exists('/dev/zfs'):
        return '/dev/zfs is not present'
    try:
        with open('/sys/module/zfs/version', encoding='ascii') as inf:
            kmod = inf.read().strip()
    except OSError:
        return 'the ZFS kernel module is not loaded'
    proc = subprocess.run(
        ['dpkg-query', '-W', '-f', '${Version}', 'zfsutils-linux'],
        check=False, capture_output=True, encoding='ascii')
    tools = proc.stdout.strip()
    if proc.returncode or not tools:
        return 'the version of the ZFS tools is unknown'
    if major_minor(kmod) != major_minor(tools):
        return f'ZFS tools {tools} do not match kernel module {kmod}'
    return None


def host_path(fname):
    """Get the path by which the host's kernel can open a file

    ZFS opens a file vdev from a kernel thread, which looks the path up from
    the host's root directory rather than the caller's. Inside a container
    the two differ, so the pool cannot be created: the kernel reports that
    the vdev does not exist. Where the container's root is an overlay, as
    Docker sets up, a file created in the container lives in the overlay's
    upper directory, and the mount options give that directory's path as
    the host sees it.

    Args:
        fname (str): Absolute path to the file, with no symbolic links

    Returns:
        str: Path for the kernel to use, which is fname itself unless the
        file is in a container's overlay root
    """
    best = []
    with open('/proc/self/mountinfo', encoding='utf-8') as inf:
        for line in inf:
            fields = line.split()
            point = fields[4]
            if (fname.startswith(point.rstrip('/') + '/') and
                    (not best or len(point) >= len(best[4]))):
                best = fields
    if not best or best[4] != '/':
        return fname
    sep = best.index('-')
    if best[sep + 1] != 'overlay':
        return fname
    for opt in best[sep + 3].split(','):
        if opt.startswith('upperdir='):
            return opt[len('upperdir='):] + fname
    return fname


def run_root(args):
    """Run a command as root

    Args:
        args (list of str): Command and its arguments

    Raises:
        ValueError: if the command fails, with whatever it had to say
    """
    proc = subprocess.run(['sudo'] + args, check=False, capture_output=True,
                          encoding='ascii')
    if proc.returncode:
        out = proc.stderr.strip() or proc.stdout.strip()
        raise ValueError(f"'{' '.join(args)}' failed: {out}")


def make_pool(pool, fname, srcdir, mnt, child_mnt):
    """Create a ZFS pool holding the files the tests look for

    Args:
        pool (str): Name for the pool
        fname (str): Path the kernel uses to open the pool's only vdev, a file
        srcdir (str): Directory to build the files in, which is not in the pool
        mnt (str): Mount point for the pool's root dataset
        child_mnt (str): Mount point for the child dataset
    """
    os.mkdir(os.path.join(srcdir, 'boot'))
    with open(os.path.join(srcdir, 'boot', 'zImage'), 'w',
              encoding='ascii') as outf:
        outf.write(ZIMAGE)
    with open(os.path.join(srcdir, 'vmlinuz'), 'w', encoding='ascii') as outf:
        outf.write(VMLINUZ)

    # -d enables no features, which keeps the pool to the format U-Boot can
    # read; lz4 compression in particular would defeat it. Without
    # cachefile=none the host would try to import the pool when it next
    # boots, long after the file has gone
    run_root(['zpool', 'create', '-d', '-f', '-o', 'ashift=12',
              '-o', 'cachefile=none', '-O', 'compression=off',
              '-O', 'atime=off', '-m', mnt, pool, fname])

    # The child dataset is mounted outside the pool's own root, so that its
    # mount point is not a directory of the root dataset as well
    run_root(['cp', '-r', os.path.join(srcdir, 'boot'), mnt])
    run_root(['zfs', 'create', '-o', f'mountpoint={child_mnt}',
              f'{pool}/ROOT'])
    run_root(['cp', os.path.join(srcdir, 'vmlinuz'), child_mnt])

    # Take the snapshot once the files are there, so that it holds them too
    run_root(['zfs', 'snapshot', f'{pool}@install'])

    # Export the pool, so that what is on disk is what the tests read
    run_root(['zpool', 'export', pool])


def destroy_pool(pool):
    """Get rid of a pool, whether or not it is still imported

    An exported pool is no longer known to the host, so this reports an
    unknown pool and that is the usual case.

    Args:
        pool (str): Name of the pool
    """
    subprocess.run(['sudo', 'zpool', 'destroy', '-f', pool], check=False,
                   capture_output=True)


@pytest.mark.boardspec('sandbox')
@pytest.mark.buildconfigspec('cmd_zfs')
class TestZfs:
    """Tests for the zfsls and zfsload commands on a pool which can be read"""

    @pytest.fixture(scope='class')
    def zfs_image(self):
        """Create a ZFS pool on a file vdev

        Yields:
            str: Path to the file holding the pool
        """
        reason = why_not_available()
        if reason:
            pytest.skip(reason)

        # The pool's name is global to the host, which may be running other
        # containers with tests of their own, so a process ID is not enough
        pool = f'ut_zfs_{uuid.uuid4().hex[:12]}'
        with tempfile.TemporaryDirectory() as pooldir, \
             tempfile.TemporaryDirectory() as srcdir, \
             tempfile.TemporaryDirectory() as mnt, \
             tempfile.TemporaryDirectory() as child_mnt:
            fname = os.path.join(os.path.realpath(pooldir), 'zfs.img')
            with open(fname, 'wb') as outf:
                outf.truncate(POOL_MB << 20)
            vdev = host_path(fname)
            try:
                if vdev != fname:
                    run_root(['mkdir', '-p', os.path.dirname(vdev)])
                    run_root(['ln', '-s', fname, vdev])
                make_pool(pool, vdev, srcdir, mnt, child_mnt)
                yield fname
            finally:
                destroy_pool(pool)
                if vdev != fname:
                    subprocess.run(['sudo', 'rm', '-f', vdev], check=False,
                                   capture_output=True)

    def test_zfs_pool(self, ubman, zfs_image):
        """Check that zfsls shows what a pool holds when given no dataset"""
        ubman.run_ut('cmd', 'cmd_test_zfs_pool', fs_image=zfs_image)

    def test_zfs_dir(self, ubman, zfs_image):
        """Check that zfsls lists the files of a dataset"""
        ubman.run_ut('cmd', 'cmd_test_zfs_dir', fs_image=zfs_image)

    def test_zfs_snap(self, ubman, zfs_image):
        """Check that zfsls reads a snapshot as well as the live dataset"""
        ubman.run_ut('cmd', 'cmd_test_zfs_snap', fs_image=zfs_image)

    def test_zfs_missing(self, ubman, zfs_image):
        """Check the paths zfsls cannot list"""
        ubman.run_ut('cmd', 'cmd_test_zfs_missing', fs_image=zfs_image)

    def test_zfs_load(self, ubman, zfs_image):
        """Check that zfsload reads a file out of a pool"""
        ubman.run_ut('cmd', 'cmd_test_zfs_load', fs_image=zfs_image)

    def test_zfs_load_count(self, ubman, zfs_image):
        """Check the byte count zfsload takes as its last argument"""
        ubman.run_ut('cmd', 'cmd_test_zfs_load_count', fs_image=zfs_image)

    def test_zfs_load_missing(self, ubman, zfs_image):
        """Check the files zfsload cannot read"""
        ubman.run_ut('cmd', 'cmd_test_zfs_load_missing', fs_image=zfs_image)
