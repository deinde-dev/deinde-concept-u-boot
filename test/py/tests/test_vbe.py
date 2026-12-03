# SPDX-License-Identifier: GPL-2.0+
# Copyright 2022 Google LLC
#
# Test addition of VBE

import os
import re

import pytest

import fit_util

# Define a base ITS which we can adjust using % and a dictionary
base_its = '''
/dts-v1/;

/ {
        description = "Example kernel";

        images {
            kernel-1 {
                data = /incbin/("%(kernel)s");
                type = "kernel";
                arch = "sandbox";
                os = "linux";
                load = <0x40000>;
                entry = <0x8>;
                compression = "%(compression)s";

%(requests)s
            };

            fdt-1 {
                description = "snow";
                data = /incbin/("%(fdt)s");
                type = "flat_dt";
                arch = "sandbox";
                load = <%(fdt_addr)#x>;
                compression = "%(compression)s";
            };
        };
        configurations {
            default = "conf-1";
            conf-1 {
                kernel = "kernel-1";
                %(conf_fdt)s
            };
        };
};
'''

# OS requests for the main test. U-Boot does not support aslr-move,
# efi-runtime-rand or wibble, but they are optional, so it skips them. It
# ignores 'notes', which is not a request.
base_requests = '''
                seed {
                    compatible = "vbe,random-seed";
                    vbe,size = <0x80>;
                    vbe,required;
                };
                aslr1 {
                    compatible = "vbe,aslr-move";
                    vbe,align = <0x100000>;
                };
                aslr2 {
                    compatible = "vbe,aslr-rand";
                };
                efi-runtime {
                    compatible = "vbe,efi-runtime-rand";
                };
                wibble {
                    compatible = "vbe,wibble";
                };
                notes {
                    compatible = "vendor,notes";
                    vbe,required;
                };
'''

# Define a base FDT - currently we don't use anything in this
base_fdt = '''
/dts-v1/;

/ {
    chosen {
    };
};
'''

# This is the U-Boot script that is run for each test. First load the FIT,
# then run the 'bootm' command, then run the unit test which checks that the
# working tree has the required things filled in according to the OS requests
# above (random, aslr2, etc.)
base_script = '''
host load hostfs 0 %(fit_addr)x %(fit)s
fdt addr %(fit_addr)x
bootm start %(fit_addr)x
bootm loados
bootm prep
echo prep_rc=$?
fdt addr
fdt print
'''

# An FDT which already holds seeds, which are not fresh
stale_fdt = '''
/dts-v1/;

/ {
    chosen {
        kaslr-seed = <0x11111111 0x22222222>;
        rng-seed = <0x33333333 0x44444444>;
    };
};
'''

def run_requests(ubman, requests, fname, fdt_src=base_fdt,
                 with_fdt=True):
    """Build a FIT with the given OS requests and prepare to boot it

    Args:
        ubman (ConsoleBase): U-Boot console
        requests (str): Request nodes to put in the kernel image
        fname (str): Leafname of the FIT to create
        fdt_src (str): Source for the devicetree to pass to the OS
        with_fdt (bool): True to include a devicetree in the configuration

    Returns:
        str: Output from preparing to boot the FIT
    """
    kernel = fit_util.make_kernel(ubman, 'vbe-kernel.bin', 'kernel')
    fdt = fit_util.make_dtb(ubman, fdt_src, 'vbe-fdt')
    fdt_out = fit_util.make_fname(ubman, 'fdt-out.dtb')

    params = {
        'fit_addr' : 0x1000,

        'kernel' : kernel,

        'fdt' : fdt,
        'fdt_out' : fdt_out,
        'fdt_addr' : 0x80000,
        'fdt_size' : 0x1000,

        'compression' : 'none',
        'requests' : requests,
        'conf_fdt' : 'fdt = "fdt-1";' if with_fdt else '',
    }
    mkimage = ubman.config.build_dir + '/tools/mkimage'
    fit = fit_util.make_fit(ubman, mkimage, base_its, params, fname,
                            base_fdt)
    params['fit'] = fit
    cmd = base_script % params

    # The fwupd node holds the U-Boot version, which looks like a sign-on
    with ubman.log.section('Kernel load'), \
            ubman.disable_check('main_signon'):
        output = ubman.run_command_list(cmd.splitlines())
    return '\n'.join(output)

@pytest.mark.boardspec('sandbox')
@pytest.mark.requiredtool('dtc')
def test_vbe_os_request(ubman):
    """Test loading an OS and dealing with requests"""
    output = run_requests(ubman, base_requests, 'test-vbe.fit')
    for name in ['aslr1', 'efi-runtime', 'wibble']:
        assert "Skipping OS request '%s': unsupported" % name in output
    assert 'notes' not in output
    assert 'prep_rc=0' in output

    ubman.run_ut('bootstd', 'vbe_test_fixup')

# Each has a name, the request nodes, a message expected from U-Boot and
# whether the boot continues
REQUEST_CASES = [
    ['unsupported', '''
                wibble {
                    compatible = "vbe,wibble";
                    vbe,required;
                };''',
     "Cannot handle required OS request 'wibble': unsupported", False],
    ['no-size', '''
                seed {
                    compatible = "vbe,random-seed";
                };''',
     "Skipping OS request 'seed': vbe,size must be at least 1", True],
    ['no-size-required', '''
                seed {
                    compatible = "vbe,random-seed";
                    vbe,required;
                };''',
     "Cannot handle required OS request 'seed': vbe,size must be at least 1",
     False],
    ['zero-size', '''
                seed {
                    compatible = "vbe,random-seed";
                    vbe,size = <0>;
                    vbe,required;
                };''',
     "Cannot handle required OS request 'seed': vbe,size must be at least 1",
     False],
    ['too-big', '''
                seed {
                    compatible = "vbe,random-seed";
                    vbe,size = <0x1000>;
                };''',
     "Skipping OS request 'seed': vbe,size 4096 exceeds maximum 256", True],
    ['aslr-size', '''
                aslr {
                    compatible = "vbe,aslr-rand";
                    vbe,size = <4>;
                    vbe,required;
                };''',
     "Cannot handle required OS request 'aslr': vbe,size must be 8", False],
    ['duplicate-required', '''
                seed {
                    compatible = "vbe,random-seed";
                    vbe,size = <0x20>;
                };
                random {
                    compatible = "vbe,random-rand";
                    vbe,size = <0x40>;
                    vbe,required;
                };''',
     "Cannot handle required OS request 'seed': duplicate request", False],
    ['duplicate', '''
                aslr {
                    compatible = "vbe,aslr-rand";
                };
                aslr-again {
                    compatible = "vbe,aslr-rand";
                };''',
     "Skipping OS request 'aslr': duplicate request", True],
]

@pytest.mark.boardspec('sandbox')
@pytest.mark.requiredtool('dtc')
@pytest.mark.parametrize('name,requests,expect,boots', REQUEST_CASES,
                         ids=[case[0] for case in REQUEST_CASES])
def test_vbe_os_request_fail(ubman, name, requests, expect, boots):
    """Test requests which cannot be handled

    A required request stops the boot. An optional one is skipped.
    """
    output = run_requests(ubman, requests, 'test-vbe-%s.fit' % name)
    assert expect in output
    assert ('prep_rc=0' in output) == boots

@pytest.mark.boardspec('sandbox')
@pytest.mark.requiredtool('dtc')
@pytest.mark.parametrize('size,expect', [(16, 64), (0x60, 0x60)])
def test_vbe_os_request_seed_size(ubman, size, expect):
    """Test that vbe,size is a minimum for the random seed

    U-Boot provides a 64-byte seed itself, so a smaller request gets that
    """
    requests = """
                seed {
                    compatible = "vbe,random-seed";
                    vbe,size = <%#x>;
                    vbe,required;
                };""" % size
    output = run_requests(ubman, requests, 'test-vbe-size.fit')
    seed = re.search(r'rng-seed = <([^>]*)>', output)
    assert seed
    assert len(seed.group(1).split()) * 4 == expect

@pytest.mark.boardspec('sandbox')
@pytest.mark.requiredtool('dtc')
@pytest.mark.parametrize('compat,size,prop,stale,expect', [
    ('vbe,aslr-rand', 4, 'kaslr-seed', '0x11111111', 8),
    ('vbe,random-seed', 0x1000, 'rng-seed', '0x33333333', 64)])
def test_vbe_os_request_stale(ubman, compat, size, prop, stale, expect):
    """Test that a skipped request does not leave a stale value

    The devicetree already holds seeds, which are not fresh. The request
    cannot be handled, but the value must not reach the OS, so U-Boot
    provides fresh data of the size it uses without the request.
    """
    requests = """
                req {
                    compatible = "%s";
                    vbe,size = <%#x>;
                };""" % (compat, size)
    output = run_requests(ubman, requests, 'test-vbe-stale.fit', stale_fdt)
    assert "Skipping OS request 'req'" in output
    assert 'prep_rc=0' in output
    assert stale not in output
    seed = re.search(r'%s = <([^>]*)>' % prop, output)
    assert seed
    assert len(seed.group(1).split()) * 4 == expect

@pytest.mark.boardspec('sandbox')
@pytest.mark.requiredtool('dtc')
@pytest.mark.parametrize('required', [False, True])
def test_vbe_os_request_no_fdt(ubman, required):
    """Test requests when no devicetree is passed to the OS

    They cannot be handled, so a required one stops the boot
    """
    requests = """
                seed {
                    compatible = "vbe,random-seed";
                    vbe,size = <0x20>;
                    %s
                };""" % ('vbe,required;' if required else '')
    output = run_requests(ubman, requests, 'test-vbe-nofdt.fit',
                          with_fdt=False)
    msg = "OS request 'seed': no devicetree is passed to the OS"
    if required:
        assert 'Cannot handle required ' + msg in output
        assert 'prep_rc=0' not in output
    else:
        assert 'Skipping ' + msg in output
        assert 'prep_rc=0' in output

# An EFI application with OS requests, booted without a devicetree
efi_its = '''
/dts-v1/;

/ {
        description = "EFI application with OS requests";

        images {
            efi {
                data = /incbin/("%(efi)s");
                type = "kernel";
                arch = "sandbox";
                os = "efi";
                compression = "none";
                load = <0x0>;
                entry = <0x0>;
%(requests)s
            };
        };
        configurations {
            default = "conf-1";
            conf-1 {
                kernel = "efi";
            };
        };
};
'''

@pytest.mark.boardspec('sandbox')
@pytest.mark.buildconfigspec('bootm_efi')
@pytest.mark.buildconfigspec('efi_rng_protocol')
@pytest.mark.requiredtool('dtc')
@pytest.mark.parametrize('compat,required,expect', [
    ('vbe,random-seed', False, None),
    ('vbe,random-seed', True, 'not handled for an EFI application'),
    ('vbe,wibble', True, 'unsupported')])
def test_vbe_os_request_efi(ubman, compat, required, expect):
    """Test requests in an EFI application

    Sandbox provides EFI_RNG_PROTOCOL, so the OS obtains its random data
    through that and an optional request for random data is ignored. A
    required request cannot be handled, so it stops the boot.
    """
    requests = """
                req {
                    compatible = "%s";
                    vbe,size = <0x20>;
                    %s
                };""" % (compat, 'vbe,required;' if required else '')
    params = {
        'efi' : ubman.config.build_dir + '/lib/efi_loader/helloworld.efi',
        'requests' : requests,
    }
    mkimage = ubman.config.build_dir + '/tools/mkimage'
    fit = fit_util.make_fit(ubman, mkimage, efi_its, params,
                            'test-vbe-efi.fit')
    ubman.restart_uboot()
    output = '\n'.join(ubman.run_command_list([
        'host load hostfs 0 1000000 %s' % fit,
        'bootm 1000000']))
    assert ('Hello, world' in output) == (not expect)
    if expect:
        assert ("Cannot handle required OS request 'req': %s" % expect in
                output)

@pytest.mark.boardspec('sandbox')
def test_vbe_extlinux_fit_no_oem(ubman):
    """Test reading a FIT from an extlinux.conf file"""
    fname = os.path.join(ubman.config.persistent_data_dir, 'vbe0.img')
    ubman.run_command(f'host bind 0 {fname}')

    ubman.run_ut('bootstd', 'vbe_test_abrec_no_oem')

@pytest.mark.boardspec('sandbox')
def test_vbe_extlinux_fit_oem(ubman):
    """Test reading an OEM FIT, then an OS FIT from an extlinux.conf file"""
    fname = os.path.join(ubman.config.persistent_data_dir, 'vbe1.img')
    ubman.run_command(f'host bind 0 {fname}')

    ubman.run_ut('bootstd', 'vbe_test_abrec_oem')
