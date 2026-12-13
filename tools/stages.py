"""Build four aligned close-ups using the C++ renderer and the original catalog.

Usage: python3 tools/stages.py /path/to/M15.zpt
Requires g++ with zlib development headers and ImageMagick (convert or magick).
"""
from pathlib import Path
from shutil import which
from subprocess import run
from tempfile import TemporaryDirectory
import argparse

ROOT = Path(__file__).resolve().parents[1]
CROP = '960x600+1100+1110'

# Illustrate two intermediate views with compact antialiased points. The
# coordinates, fluxes and hues are those of the full-resolution core render.
POINTS = """
        if (stage <= 2) {
            double amp = stage == 1 ? 5. : f;
            RGB color = stage == 1 ? RGB{1,1,1} : hue;
            for (int j=int(y)-10; j<=int(y)+10; ++j)
                for (int i=int(x)-10; i<=int(x)+10; ++i) {
                    double d2 = sq(i-x)+sq(j-y);
                    light.add(i,j,color*(amp*exp(-d2/(stage==1?2.:4.))));
                }
            return;
        }
"""


def variant():
    src = (ROOT / 'm15.cpp').read_text(encoding='utf-8')
    # Only the temporary translation unit changes. The final pass keeps the
    # original camera geometry, point-spread function and per-pixel noise.
    def replace(old, new):
        nonlocal src
        if src.count(old) != 1:
            raise ValueError(f'Expected a unique marker in m15.cpp: {old}')
        src = src.replace(old, new)

    replace('struct Camera {', 'int stage;\nstruct Camera {')
    replace('        scatter.add(', POINTS + '        scatter.add(')
    replace('if(f<50)return;', 'if(stage<4 || f<50)return;')
    replace('double grain=', 'if(stage<=2){L=light.at(i,j);gain=1.;}\n            double grain=')
    replace('double code=black[k]+(255-black[k])*val+grain+noise();',
            'double code=black[k]+(255-black[k])*val+(stage<=2?0:grain+noise());')
    return src.partition('int main(')[0] + """
int main(int argc,char **argv) {
    auto stars=readCatalog(argv[1]);
    Density rho(stars);
    for(stage=1; stage<=4; ++stage)
        Camera(3840,2880,42).make(stars,rho,"step"+to_string(stage)+".png",false);
}
"""


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument('catalog', nargs='?', type=Path, default=ROOT.parent / 'M15.zpt')
    args = parser.parse_args()
    catalog = args.catalog.resolve(strict=True)
    converter = which('magick') or which('convert')
    if not converter:
        parser.error('ImageMagick not found')
    with TemporaryDirectory() as tmp:
        path = Path(tmp)
        (path / 'stages.cpp').write_text(variant(), encoding='utf-8')
        run(['g++', '-std=c++17', '-O3', 'stages.cpp', '-lz', '-o', 'render'], cwd=path, check=True)
        run([path / 'render', catalog], cwd=path, check=True)
        (ROOT / 'assets').mkdir(exist_ok=True)
        for stage in range(1,5):
            run([converter, f'step{stage}.png', '-crop', CROP, '+repage', '-strip',
                 '-sampling-factor', '4:4:4', '-quality', '92', ROOT / 'assets' / f'step{stage}.jpg'],
                cwd=path, check=True)


if __name__ == '__main__':
    main()
