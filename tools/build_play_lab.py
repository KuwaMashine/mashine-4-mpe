"""Compile the lab panel and inline its assets in one offline HTML file."""
import base64
import json
import markdown
from pathlib import Path
import subprocess
import sys

root = Path(__file__).resolve().parents[1]
compiler = [sys.argv[1] if len(sys.argv)>1 else 'zig', *(
    'cc -target wasm32-freestanding -std=gnu11 -O2 -fno-builtin -fwrapv -w -DBEATBOX=1 '
    '-DCLIPPER_SYNTH=0 -nostdlib -Wl,--no-entry -Wl,--export-memory -Wl,-s '
    '-Ifirmware/src -Ifirmware/hal -Ibuild/gen '
).split()]
def compile_wasm(source, target):
    subprocess.run([*compiler, source, "-o", target], cwd=root, check=True)

compile_wasm("web/play-panel.c", "build/panel.wasm")
if "--test" in sys.argv[2:]:
    compile_wasm("tests/lab_peer.c", "build/peer.wasm")

def read(path):
    return (root/path).read_text(encoding="utf-8")
output = read('web/play-panel.html').replace('@worklet@',read('web/lab-audio.js')).replace('@code@',read('web/play-panel.js') + '\n' + read('web/lab-bridge.js'))
output=output.replace('@wasm@',base64.b64encode((root/'build/panel.wasm').read_bytes()).decode())
output=output.replace('@bank@',json.dumps(json.loads(read('assets/beatbox-sets/index.json'))['sets']))
manual = markdown.markdown(read("BEATBOX.md"), extensions=["tables", "toc"])
output = output.replace("@manual@", manual)
(root/'build/Mashine 4 MPE Lab.html').write_text(output,encoding='utf-8')
