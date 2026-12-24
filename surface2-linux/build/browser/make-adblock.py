#!/usr/bin/python3 -I
"""make-adblock.py OUT.json LIST...  -- turn public filter lists into a WebKit content-blocker rule set.

Only the rule kinds WebKit can match cheaply are taken:
  hosts lines ("127.0.0.1 host") and "||host^" (optionally "$third-party")  -> block the host and its subdomains
  "##selector" and "site.pl,other.pl##selector"                             -> hide elements
Everything else (path patterns, exceptions, scriptlets, procedural selectors) is skipped, so this is
lighter and weaker than uBlock Origin.  Lists are data from the network: run with -I, never import them.
"""
import json, re, sys

HOST = re.compile(r'^[a-z0-9]([a-z0-9-]*[a-z0-9])?(\.[a-z0-9]([a-z0-9-]*[a-z0-9])?)+$')
BAD_SEL = (':has-text', ':upward', ':xpath', ':matches-', ':remove', ':style', ':contains', ':-abp-', ':watch-attr',
           ':min-text', ':others', ':nth-ancestor', ':if(', ':if-not(', ':has(', '{', '}', '\\')
# never block these outright even if a list says so (login, video and consent flows break)
KEEP = ('google.com', 'gstatic.com', 'googlevideo.com', 'youtube.com', 'ytimg.com', 'googleapis.com')

def main():
    out, lists = sys.argv[1], sys.argv[2:]
    block, block3p, hide_all, hide = set(), set(), [], {}
    for path in lists:
        for line in open(path, encoding='utf-8', errors='replace'):
            line = line.strip()
            if not line or line[0] in '![':
                continue
            m = re.match(r'^(?:0\.0\.0\.0|127\.0\.0\.1)\s+(\S+)$', line)
            if m:
                if HOST.match(m.group(1)) and m.group(1) != 'localhost':
                    block.add(m.group(1))
                continue
            if line.startswith('||'):
                m = re.match(r'^\|\|([a-z0-9.-]+)\^(\$third-party|\$3p)?$', line)
                if m and HOST.match(m.group(1)):
                    (block3p if m.group(2) else block).add(m.group(1))
                continue
            if '##' in line and '#@#' not in line and '#?#' not in line and '#$#' not in line:
                doms, sel = line.split('##', 1)
                if not sel or sel.startswith('+js') or sel.startswith('^') or any(b in sel for b in BAD_SEL) or len(sel) > 300:
                    continue
                if not doms:
                    hide_all.append(sel)
                    continue
                doms = doms.split(',')
                if any(d.startswith('~') or not HOST.match(d) for d in doms):
                    continue
                hide.setdefault(sel, set()).update(doms)
    block = {h for h in block if not any(h == k or h.endswith('.' + k) for k in KEEP)}
    block3p -= block

    def host_re(h):
        return r'^[a-z]+://([a-z0-9-]+\.)*' + h.replace('.', r'\.').replace('-', r'\-') + '[:/]'
    rules = []
    for h in sorted(block):
        rules.append({'trigger': {'url-filter': host_re(h)}, 'action': {'type': 'block'}})
    for h in sorted(block3p):
        rules.append({'trigger': {'url-filter': host_re(h), 'load-type': ['third-party']}, 'action': {'type': 'block'}})
    # selectors are grouped so that the rule count stays small
    for i in range(0, len(hide_all), 40):
        rules.append({'trigger': {'url-filter': '.*'},
                      'action': {'type': 'css-display-none', 'selector': ', '.join(hide_all[i:i + 40])}})
    by_doms = {}
    for sel, doms in hide.items():
        by_doms.setdefault(tuple(sorted(doms)), []).append(sel)
    for doms, sels in sorted(by_doms.items()):
        for i in range(0, len(sels), 40):
            rules.append({'trigger': {'url-filter': '.*', 'if-domain': ['*' + d for d in doms]},
                          'action': {'type': 'css-display-none', 'selector': ', '.join(sels[i:i + 40])}})
    json.dump(rules, open(out, 'w'), separators=(',', ':'))
    print('%d rules: %d hosts, %d third-party hosts, %d generic and %d per-site selectors'
          % (len(rules), len(block), len(block3p), len(hide_all), len(hide)))

main()
