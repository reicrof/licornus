"""Split a validated release into the app, the public SDK and one ZIP per package."""
from pathlib import Path
import argparse
import json
import zipfile

parser = argparse.ArgumentParser(description=__doc__)
parser.add_argument('build', type=Path)
args = parser.parse_args()
build = args.build.resolve()
platform = (build/'.licornus-build').read_text()
if not build.name.endswith('-release'):
    raise SystemExit('Expected a standard release build')
dist = build/'archives'
dist.mkdir(exist_ok=True)


def archive(path, name, folder):
    file = dist/f'{name}-{platform}.zip'
    with zipfile.ZipFile(file, 'w', compression=zipfile.ZIP_DEFLATED, compresslevel=5) as z:
        for item in sorted(path.rglob('*')):
            relative = item.relative_to(path)
            if path.name == 'app' and relative.parts[0] in ('installed', 'exports'):
                if relative.parts == ('installed',):
                    z.writestr(folder+'/installed/', b'')
                continue
            if item.is_file():
                z.write(item, folder+'/'+relative.as_posix())
    with zipfile.ZipFile(file) as z:
        assert z.testzip() is None
    print(file)


archive(build/'app', 'licornus', 'app')
archive(build/'sdk', 'licornus-sdk', 'sdk')
for game in sorted((build/'packages').iterdir()):
    m = json.loads((game/'game.json').read_text())
    assert m['platform'] == platform and m['id'] == game.name
    archive(game, game.name, game.name)
