# SPDX-License-Identifier: GPL-2.0+
#
# Copyright 2026 Simon Glass <sjg@chromium.org>
#
"""Adapt picked commits to a tree with a separate config for each phase

When each build phase (U-Boot proper and each xPL phase, such as SPL) has its
own config, CONFIG_FOO means the value for the phase being built, so plain
IS_ENABLED(CONFIG_FOO) and obj-$(CONFIG_FOO) do the right thing everywhere.
The macros which used to pick the phase's option no longer exist:
CONFIG_IS_ENABLED(), CONFIG_VAL(), CONFIG_IF_ENABLED_INT(),
config_opt_enabled() and the $(PHASE_), $(XPL_), $(SPL_) and $(SPL_TPL_)
Makefile variables.

Commits picked from a tree without a split config still use them. This module
finds them in the lines a commit adds and converts them. It also finds the
options which such a commit keeps out of SPL without an SPL Kconfig option:
upstream, CONFIG_IS_ENABLED(FOO) is false in SPL when there is no
CONFIG_SPL_FOO, but here CONFIG_FOO takes U-Boot proper's value in SPL unless
its Kconfig entry has 'phases ppl'.

A few options are renamed, since the old name would take each phase's own
value: CONFIG_TEXT_BASE is U-Boot proper's text base in every phase upstream,
but here it would be SPL_TEXT_BASE in SPL, so the tree calls it
CONFIG_PPL_TEXT_BASE. A commit which uses the old name still builds for SPL,
silently with the wrong value, so this module renames it in the lines a
commit adds.

The functions here work on text, so the caller provides the git output.
"""

from collections import namedtuple
import os
import re

from u_boot_pylib import xpl

# The header which defines (or no longer defines) CONFIG_IS_ENABLED()
KCONFIG_H = 'include/linux/kconfig.h'

# The table of xPL phases, which gives the Kconfig prefix of each
XPL_PHASES = 'scripts/xpl_phases'

# Files which mention the old macros on purpose, so are left alone
SKIP_PATHS = (
    '.pickman-history',
    'include/linux/kconfig.h',
    'scripts/basic/fixdep.c',
    'scripts/checkpatch.pl',
    'tools/pickman/',
    'tools/qconfig.py',
)

# Files which hold code, so are converted; anything else, such as
# documentation, is reported but left for a person to update
CODE_EXTS = ('.c', '.h', '.S', '.lds', '.dts', '.dtsi')
MAKE_NAMES = ('Makefile', 'Kbuild')

# Prefix of an option renamed so that it keeps U-Boot proper's value in every
# phase
PPL_PREFIX = 'PPL_'

# Kind of Finding for a renamed option
RENAMED = 'renamed option'

# Extended regex matching the Kconfig lines which define any option or
# choice, along with the 'phases' lines which say which phases an entry
# applies to
KCONFIG_DEF = r'^\s*((menu)?config\s+[A-Z0-9_]+|choice\b|phases\s)'

# The line which keeps an option out of the xPL phases
PHASES_PPL = '\tphases ppl\n'

# Regex matching the line which gives an option's type
RE_TYPE = re.compile(r'\s+(bool|tristate|int|hex|string|def_bool|'
                     r'def_tristate)\b')

# Name of U-Boot proper in a Kconfig 'phases' line
PRIMARY_PHASE = 'ppl'

# An old-style construct found in a line added by a commit
#
# path (str): File path
# line (int): Line number in the new file
# kind (str): Construct found, e.g. 'CONFIG_IS_ENABLED()'
# option (str): Option it refers to (without CONFIG_), or None
# text (str): The added line
Finding = namedtuple('Finding', 'path,line,kind,option,text')

RE_CIE = re.compile(r'\bCONFIG_IS_ENABLED\((\s*)(?:CONFIG_)?([A-Z0-9_]+)')
RE_VAL = re.compile(r'\bCONFIG_VAL\(\s*([A-Z0-9_]+)\s*\)')
RE_IF_INT = re.compile(r'\bCONFIG_IF_ENABLED_INT\((\s*)(?:CONFIG_)?'
                       r'([A-Z0-9_]+)(\s*,\s*)(?:CONFIG_)?([A-Z0-9_]+)')
RE_COE = re.compile(r'\bconfig_opt_enabled\(\s*(?:CONFIG_)?([A-Z0-9_]+)?')
RE_MAKE = re.compile(r'CONFIG_\$\((?:PHASE_|XPL_|SPL_TPL_|SPL_)\)'
                     r'([A-Za-z0-9_]*)')

# Kinds of construct, in the order they are searched for
KINDS = (
    ('CONFIG_IS_ENABLED()', RE_CIE, 2),
    ('CONFIG_VAL()', RE_VAL, 1),
    ('CONFIG_IF_ENABLED_INT()', RE_IF_INT, 2),
    ('config_opt_enabled()', RE_COE, 1),
    ('CONFIG_$(PHASE_)', RE_MAKE, 1),
)

# Kinds whose option is kept out of xPL upstream when it has no xPL variant
PHASE_KINDS = ('CONFIG_IS_ENABLED()', 'CONFIG_IF_ENABLED_INT()',
               'config_opt_enabled()', 'CONFIG_$(PHASE_)')


def is_split(kconfig_h):
    """Check whether a tree has a separate config for each phase

    Args:
        kconfig_h (str): Contents of include/linux/kconfig.h

    Returns:
        bool: True if CONFIG_IS_ENABLED() is no longer defined
    """
    return not re.search(r'#\s*define\s+CONFIG_IS_ENABLED\b', kconfig_h)


def skip_path(path):
    """Check whether a file mentions the old macros on purpose

    Args:
        path (str): File path

    Returns:
        bool: True to leave the file alone
    """
    return any(path == skip or (skip.endswith('/') and path.startswith(skip))
               for skip in SKIP_PATHS)


def is_kconfig(path):
    """Check whether a file is a Kconfig file

    Args:
        path (str): File path

    Returns:
        bool: True if the file holds Kconfig options
    """
    return os.path.basename(path).startswith('Kconfig')


def can_rename(path):
    """Check whether a file can refer to a renamed option

    Documentation is left alone, since this tree keeps the old names there.

    Args:
        path (str): File path

    Returns:
        bool: True if the file is code, a Kconfig file or a defconfig
    """
    return (is_code(path) or is_kconfig(path) or
            path.endswith(('_defconfig', '.config')))


def rename_regex(path, names):
    """Get a regex matching the use of renamed options in a file

    Args:
        path (str): File path
        names (iterable of str): Old names of the options, e.g. 'TEXT_BASE'

    Returns:
        re.Pattern: Pattern whose group 1 is the old name; a Kconfig file
            uses it bare, anything else with the CONFIG_ prefix
    """
    prefix = '' if is_kconfig(path) else 'CONFIG_'
    return re.compile(rf"\b{prefix}({'|'.join(sorted(names))})\b")


def is_code(path):
    """Check whether a file holds code which can be converted

    Args:
        path (str): File path

    Returns:
        bool: True if the file is source code or a Makefile
    """
    name = os.path.basename(path)
    return (name.endswith(CODE_EXTS) or name.startswith(MAKE_NAMES) or
            name.endswith('.mk'))


def parse_added(diff):
    """Find the lines added by a diff

    Args:
        diff (str): Output of 'git diff', preferably with -U0

    Returns:
        list of tuple: (path, line, text) for each added line, where line is
            the line number in the new file
    """
    added = []
    path = None
    line = 0
    for text in diff.splitlines():
        if text.startswith('+++ '):
            path = text[6:] if text.startswith('+++ b/') else None
        elif text.startswith('@@'):
            match = re.match(r'@@ -\S+ \+(\d+)', text)
            line = int(match.group(1))
        elif path and text.startswith('+'):
            added.append((path, line, text[1:]))
            line += 1
        elif text.startswith(' '):
            line += 1
    return added


def find(added, renamed=frozenset()):
    """Find old-style constructs in added lines

    Args:
        added (list of tuple): (path, line, text) as returned by parse_added()
        renamed (set of str): Old names of renamed options, from
            get_renamed()

    Returns:
        list of Finding: Constructs found, in order
    """
    found = []
    for path, line, text in added:
        if skip_path(path):
            continue
        for kind, regex, group in KINDS:
            for match in regex.finditer(text):
                found.append(Finding(path, line, kind, match.group(group),
                                     text))
        if renamed and can_rename(path):
            for match in rename_regex(path, renamed).finditer(text):
                found.append(Finding(path, line, RENAMED, match.group(1),
                                     text))
    return found


def get_prefixes(text):
    """Get the prefixes of the Kconfig options for each xPL phase

    Args:
        text (str): Contents of scripts/xpl_phases, or '' if the tree does not
            have it, in which case it has the original three phases

    Returns:
        tuple of str: Prefix of each phase, e.g. ('TPL_', 'VPL_', 'SPL_')
    """
    phases = xpl.parse_phases(text) if text else xpl.DEFAULT_PHASES
    return tuple(f'{phase.upper()}_' for phase in phases)


def kconfig_regex(prefixes):
    """Get a regex matching the Kconfig lines which define xPL options

    Args:
        prefixes (tuple of str): Prefix of each phase, from get_prefixes()

    Returns:
        str: Extended regex, e.g. matching 'config SPL_FOO'
    """
    return rf"^\s*(menu)?config\s+({'|'.join(prefixes)})"


def get_variants(kconfig_grep, prefixes):
    """Get the options which have an xPL variant

    Args:
        kconfig_grep (str): Output of grepping the Kconfig files with
            kconfig_regex(), e.g. 'config SPL_...' lines
        prefixes (tuple of str): Prefix of each phase, from get_prefixes()

    Returns:
        set of str: Option names (without the phase prefix) which have a
            variant for at least one xPL phase
    """
    variants = set()
    for match in re.finditer(rf"config\s+(?:{'|'.join(prefixes)})"
                             r'([A-Z0-9_]+)', kconfig_grep):
        variants.add(match.group(1))
    return variants


def _parse_entries(kconfig_grep):
    """Get the options defined in the Kconfig files, with their phases

    Args:
        kconfig_grep (str): Output of grepping the Kconfig files with
            KCONFIG_DEF

    Returns:
        list of list: [name, phases] for each entry, where phases is the list
            of words in its 'phases' line, or None if it has none
    """
    entries = []
    choice = False
    for line in kconfig_grep.splitlines():
        fields = line.split()
        if fields[:1] == ['phases']:
            # The 'phases' line of a choice is not the option's
            if entries and not choice:
                entries[-1][1] = fields[1:]
        elif fields[:1] == ['choice']:
            choice = True
        elif len(fields) > 1 and fields[0] in ('config', 'menuconfig'):
            entries.append([fields[1], None])
            choice = False
    return entries


def get_renamed(kconfig_grep):
    """Get the options which this tree renames with the PPL_ prefix

    An entry whose 'phases' line leaves out U-Boot proper does not define the
    old name there, e.g. 'config TEXT_BASE' with 'phases spl tpl' is the text
    base of each xPL phase, so it does not stop TEXT_BASE counting as renamed.

    Args:
        kconfig_grep (str): Output of grepping the Kconfig files with
            KCONFIG_DEF, e.g. 'config PPL_TEXT_BASE' lines, each followed by
            the 'phases' line of its entry, if it has one

    Returns:
        set of str: Old names, e.g. 'TEXT_BASE', where the tree has an option
            with the PPL_ prefix but none with the old name in U-Boot proper
    """
    entries = _parse_entries(kconfig_grep)
    symbols = {name for name, _ in entries}
    proper = {name for name, phases in entries
              if phases is None or PRIMARY_PHASE in phases}
    return {name[len(PPL_PREFIX):] for name in symbols
            if name.startswith(PPL_PREFIX)} - proper


def get_phased(kconfig_grep):
    """Get the options which have a 'phases' line

    Such an option is either for U-Boot proper only, or has its own symbol
    for some xPL phases, so its value in xPL does not come from U-Boot
    proper.

    Args:
        kconfig_grep (str): Output of grepping the Kconfig files with
            KCONFIG_DEF

    Returns:
        set of str: Option names
    """
    return {name for name, phases in _parse_entries(kconfig_grep) if phases}


def needs_phases(found, variants, phased, prefixes):
    """Find options which need 'phases ppl'

    Upstream, these are only enabled in U-Boot proper, since the code or
    Makefile asks for the phase's option and there is no xPL variant. Here,
    unless the option has 'phases ppl', it takes U-Boot proper's value in
    xPL too.

    Args:
        found (list of Finding): Constructs found
        variants (set of str): Options with an xPL variant written out by
            hand, e.g. SPL_FOO
        phased (set of str): Options with a 'phases' line, from get_phased()
        prefixes (tuple of str): Prefix of each phase, from get_prefixes()

    Returns:
        list of str: Sorted option names
    """
    known = variants | phased
    need = set()
    for item in found:
        if (item.kind in PHASE_KINDS and item.option and is_code(item.path)
                and not item.option.startswith(prefixes) and
                item.option not in known):
            need.add(item.option)
    return sorted(need)


def add_phases(text, option):
    """Add 'phases ppl' to each entry for an option in a Kconfig file

    The line goes after the line giving the option's type, if the entry has
    one, else just after the 'config' line.

    Args:
        text (str): Contents of the Kconfig file
        option (str): Option to update

    Returns:
        str: New contents, the same as @text if it has no entry for @option
    """
    lines = text.splitlines(keepends=True)
    out = []
    i = 0
    while i < len(lines):
        out.append(lines[i])
        if not re.match(rf'\s*(menu)?config\s+{option}\s*$', lines[i]):
            i += 1
            continue

        # Look through the entry's attributes for its type
        j = i + 1
        ins = j
        while (j < len(lines) and lines[j].strip() and lines[j][0] in ' \t'
               and lines[j].split()[0] not in ('help', '---help---')):
            if RE_TYPE.match(lines[j]):
                while lines[j].rstrip('\n').endswith('\\'):
                    j += 1
                ins = j + 1
                break
            j += 1
        out.extend(lines[i + 1:ins])
        out.append(PHASES_PPL)
        i = ins
    return ''.join(out)


def _split_args(text, start):
    """Split the arguments of a call, respecting brackets and strings

    Args:
        text (str): Text containing the call
        start (int): Position just after the opening bracket

    Returns:
        tuple: (list of str, int) giving the raw arguments and the position
            of the closing bracket, or (None, None) if it is not found
    """
    args = []
    depth = 0
    quote = None
    pos = start
    for pos in range(start, len(text)):
        char = text[pos]
        if quote:
            if char == quote and text[pos - 1] != '\\':
                quote = None
        elif char in '"\'':
            quote = char
        elif char in '([{':
            depth += 1
        elif char in ')]}' and depth:
            depth -= 1
        elif char == ')':
            args.append(text[start:pos])
            return args, pos
        elif char == ',' and not depth:
            args.append(text[start:pos])
            start = pos + 1
    return None, None


def _convert_coe(text):
    """Convert config_opt_enabled() calls to IS_ENABLED()

    config_opt_enabled(CONFIG_FOO, value, default) becomes
    IS_ENABLED(CONFIG_FOO, (value), (default)), keeping the layout of the
    arguments. A call which does not have three arguments is left alone.

    Args:
        text (str): Source text

    Returns:
        str: Converted text
    """
    out = []
    pos = 0
    for match in re.finditer(r'\bconfig_opt_enabled\(', text):
        if match.start() < pos:
            continue
        args, end = _split_args(text, match.end())
        if not args or len(args) != 3:
            continue
        wrapped = [args[0]]
        for arg in args[1:]:
            lead = arg[:len(arg) - len(arg.lstrip())]
            wrapped.append(f'{lead}({arg.strip()})')
        out.append(text[pos:match.start()])
        out.append(f"IS_ENABLED({','.join(wrapped)})")
        pos = end + 1
    out.append(text[pos:])
    return ''.join(out)


def rename(path, text, where):
    """Use the new names of renamed options on some lines of a file

    Only the lines given are changed. Elsewhere the old name may be one which
    convert() produces, e.g. CONFIG_TEXT_BASE from CONFIG_VAL(TEXT_BASE),
    which means the phase's own value, as it should.

    Args:
        path (str): File path
        text (str): File contents
        where (dict): Line number -> set of old names used on that line

    Returns:
        str: New contents
    """
    lines = text.splitlines(keepends=True)
    for num, names in where.items():
        if num <= len(lines):
            lines[num - 1] = rename_regex(path, names).sub(
                rf'{"" if is_kconfig(path) else "CONFIG_"}{PPL_PREFIX}\1',
                lines[num - 1])
    return ''.join(lines)


def convert(path, text, where=None):
    """Convert old-style constructs in a file

    Renamed options are renamed first, so that an old name which a
    conversion produces is left alone.

    Args:
        path (str): File path, used to decide whether the file is code
        text (str): File contents
        where (dict): Line number -> set of old names of renamed options
            used on that line, or None if there are none

    Returns:
        str: Converted contents, unchanged if the file is neither code nor
            able to use a renamed option, or is one which mentions the old
            macros on purpose
    """
    if skip_path(path):
        return text
    if where and can_rename(path):
        text = rename(path, text, where)
    if not is_code(path):
        return text
    text = RE_CIE.sub(r'IS_ENABLED(\1CONFIG_\2', text)
    text = RE_VAL.sub(r'CONFIG_\1', text)
    text = RE_IF_INT.sub(r'IF_ENABLED_INT(\1CONFIG_\2\3CONFIG_\4', text)

    # A call nested in the arguments of another is converted on a later pass
    while True:
        new = _convert_coe(text)
        if new == text:
            break
        text = new
    return RE_MAKE.sub(r'CONFIG_\1', text)


def format_report(found, need):
    """Format a report of what was found

    Args:
        found (list of Finding): Constructs found
        need (list of str): Options which need 'phases ppl'

    Returns:
        list of str: Lines of the report, empty if there is nothing to report
    """
    lines = []
    for item in found:
        where = f'{item.path}:{item.line}'
        if item.kind == RENAMED:
            lines.append(f'{where}: {item.option} is {PPL_PREFIX}'
                         f'{item.option} here')
            continue
        if not is_code(item.path):
            where += ' (not code, so not converted)'
        lines.append(f'{where}: {item.kind} {item.option or ""}'.rstrip())
    if need:
        lines.append("Only enabled in U-Boot proper upstream, so need 'phases "
                     f"ppl': {' '.join(need)}")
    return lines
