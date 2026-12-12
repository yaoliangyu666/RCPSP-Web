"""Static UI sanity checks used by CI.

Catches the most common front-end regressions without a browser:
- every id referenced by app.js / testcenter.js exists in index.html
- every <dialog> points at an existing title id
- the removed quick links do not creep back
"""
import re
import sys
from pathlib import Path

ROOT = Path(__file__).resolve().parents[1]
STATIC = ROOT / 'static'


def main() -> int:
    html = (STATIC / 'index.html').read_text(encoding='utf-8')
    js = (STATIC / 'app.js').read_text(encoding='utf-8') + '\n' + (STATIC / 'testcenter.js').read_text(encoding='utf-8')
    ids = set(re.findall(r'id="([^"]+)"', html))
    refs = set(re.findall(r"\$\('([^']+)'\)", js)) | set(re.findall(r"getElementById\('([^']+)'\)", js))
    problems = []

    missing = sorted(ref for ref in refs if ref not in ids)
    if missing:
        problems.append('JS references missing ids: ' + ', '.join(missing))

    for dialog_id, title_id in re.findall(r'<dialog[^>]*id="([^"]+)"[^>]*aria-labelledby="([^"]+)"', html):
        if title_id not in ids:
            problems.append(f'{dialog_id} aria-labelledby points at missing id {title_id}')

    for legacy in ('originalExample', 'psplibExample'):
        if legacy in html or legacy in js:
            problems.append(f'removed quick link still referenced: {legacy}')

    for message in problems:
        print('FAIL', message)
    if not problems:
        print(f'OK  {len(refs)} JS id references, {len(ids)} html ids')
    return 1 if problems else 0


if __name__ == '__main__':
    sys.exit(main())
