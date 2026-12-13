"""Make a portable ZIP. Run python3 tools/offline.py in the app folder."""
import base64
import json
from pathlib import Path
from zipfile import ZipFile, ZIP_DEFLATED

root = Path(__file__).resolve().parents[1]
payload = base64.b64encode((root/'assets/stars.bin').read_bytes()).decode()
cpp = json.dumps((root/'m15.cpp').read_text()).replace('</', '<\\/')
data = f'window.localCatalog="{payload}";\nwindow.localCpp={cpp};'
html = (root/'index.html').read_text().replace('<script src="viewer.js"', '<script src="local.js"></script>\n<script src="viewer.js"')
with ZipFile(root.parent/'M15-app.zip', 'w', ZIP_DEFLATED) as z:
    z.writestr('m15/index.html', html)
    z.writestr('m15/local.js', data)
    for file in [*root.glob('assets/*'),*(root/n for n in ['m15.cpp','viewer.js','sky.css','M15-source.zip','README.md'])]:
        if file.name!='stars.bin':
            z.write(file, 'm15/'+file.relative_to(root).as_posix())
