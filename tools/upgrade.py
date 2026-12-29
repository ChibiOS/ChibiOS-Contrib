#!/usr/bin/env python3
"""Upgrade ChibiOS configuration files to the current templates.

Regenerates chconf.h, halconf.h and STM32 mcuconf.h files from the templates of
a ChibiOS tree, keeping the values set by each project.
"""

import argparse
import re
import sys
from pathlib import Path

NAMES = ('chconf.h', 'halconf.h', 'mcuconf.h')

# A whole #define, including continuation lines.
DEFINE = re.compile(
    r'^(?P<head>[ \t]*#[ \t]*define[ \t]+(?P<name>\w+)(?:\([^)\n]*\))?)'
    r'(?P<value>(?:[^\n]*\\\n)*[^\n]*)$', re.M)
INCLUDE = re.compile(r'^[ \t]*#[ \t]*include[ \t]+\S+', re.M)
# Settings owned by ChibiOS, dropped when they are no longer in the template.
OWNED = re.compile(r'_?CH_(CFG|DBG)_|_CHIBIOS_|(MMC|SPI|SIO|SERIAL|I2C|ADC|CAN)_')


def defines(text):
    return {m['name']: m for m in DEFINE.finditer(text)}


def render_ftl(text, header):
    """Render a FreeMarker configuration template with its default values."""
    text = re.sub(r'\[#--.*?--\]\n?', '', text, flags=re.S)
    text = re.sub(r'\$\{doc\.\w+!+"((?:[^"\\]|\\.)*)"\}',
                  lambda m: m[1].replace('\\"', '"'), text)
    text = re.sub(r'/\*\n\[@license[^\n]*\n\*/', lambda _: header, text)
    text = re.sub(r'^\[[#@][^\n]*\]\n', '', text, flags=re.M)
    if '${' in text or re.search(r'^\[/?[#@]', text, re.M):
        raise ValueError('unsupported FreeMarker syntax')
    return text.lstrip('\n')


class Templates:
    def __init__(self, chibios):
        def load(path):
            return (chibios / path).read_text(encoding='utf-8')

        self.rt = load('os/rt/templates/chconf.h')
        self.nil = load('os/nil/templates/chconf.h')
        self.hal = load('os/hal/templates/halconf.h')
        header = re.match(r'/\*.*?\*/', self.hal, re.S)[0]
        self.mcu = []
        conf = chibios / 'tools/ftl/processors/conf'
        for path in sorted(conf.glob('mcuconf_*/mcuconf.h.ftl')):
            text = render_ftl(path.read_text(encoding='utf-8'), header)
            self.mcu.append((self.mcu_ids(text), text))

    @staticmethod
    def mcu_ids(text):
        """Device names, without the family wide one such as STM32F4xx."""
        ids = re.findall(r'^#define[ \t]+(\w+)_MCUCONF\b', text, re.M)
        return {i for i in ids if not re.fullmatch(r'STM32\w\wxx', i)}

    def find(self, name, text):
        if name == 'halconf.h':
            return self.hal
        if name == 'chconf.h':
            return self.nil if '_CHIBIOS_NIL_CONF_' in text else self.rt
        ids = self.mcu_ids(text)
        best = max(self.mcu, key=lambda t: len(t[0] & ids), default=(set(), None))
        return best[1] if best[0] & ids else None


def upgrade(text, template):
    """Return the template with the values of text, and the dropped names."""
    old, new = defines(text), defines(template)

    def keep_value(match):
        prev = old.get(match['name'])
        if prev is None or not prev['value'].strip() or not match['value'].strip():
            return match[0]
        if prev['value'].split() == match['value'].split():
            return match[0]
        if '\\\n' in prev['value'] or '\\\n' in match['value']:
            return prev[0]
        pad = re.match(r'[ \t]*', match['value'])[0]
        return match['head'] + pad + prev['value'].strip()

    out = DEFINE.sub(keep_value, template)

    extra, dropped = [], []
    for name, match in old.items():
        if name in new or not match['value'].strip():
            continue
        if OWNED.match(name) or name.startswith('STM32_'):
            dropped.append(name)
        else:
            extra.append(match[0])
    present = {' '.join(i.split()) for i in INCLUDE.findall(template)}
    extra += [i for i in INCLUDE.findall(text) if ' '.join(i.split()) not in present]
    if extra:
        end = out.rindex('#endif')
        out = out[:end] + '\n'.join(extra) + '\n\n' + out[end:]
    return out, dropped


def main():
    parser = argparse.ArgumentParser(description=__doc__.split('\n\n')[0])
    parser.add_argument('-p', '--path', type=Path, required=True, action='append',
                        help='project folder or configuration file, can be repeated')
    parser.add_argument('-c', '--chibios', type=Path, required=True, help='ChibiOS folder')
    parser.add_argument('-n', '--check', action='store_true',
                        help='only list the outdated files, exit with 1 if there are any')
    parser.add_argument('-v', '--verbose', action='store_true', help='list the dropped settings')
    args = parser.parse_args()

    if not (args.chibios / 'os/hal/templates/halconf.h').is_file():
        parser.error('not a ChibiOS folder: {}'.format(args.chibios))
    templates = Templates(args.chibios)

    outdated = 0
    for root in args.path:
        files = [root] if root.is_file() else sorted(
            f for f in root.rglob('*.h') if f.name in NAMES)
        for path in files:
            raw = path.read_bytes().decode('utf-8')
            text = raw.replace('\r\n', '\n')
            if not text.strip():
                continue
            template = templates.find(path.name, text)
            if template is None:
                if args.verbose:
                    print('no template:', path)
                continue
            out, dropped = upgrade(text, template)
            if out == text:
                continue
            outdated += 1
            print('outdated:' if args.check else 'updated:', path)
            if args.verbose and dropped:
                print('  dropped:', ' '.join(dropped))
            if not args.check:
                if '\r\n' in raw:
                    out = out.replace('\n', '\r\n')
                path.write_bytes(out.encode('utf-8'))
    return 1 if args.check and outdated else 0


if __name__ == '__main__':
    sys.exit(main())
