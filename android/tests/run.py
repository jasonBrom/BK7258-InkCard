"""JDK 17+ smoke tests. No devices or user data needed."""
from pathlib import Path
from subprocess import run
import os, sys, tempfile

here=Path(__file__).resolve().parent
app=here.parent
repo=app.parent
src=app/'link/src/dev/inkcard/link'
tap=app/'src/dev/inkcard/tap'
jdk=Path(os.environ['JAVA_HOME'])/'bin' if os.getenv('JAVA_HOME') else None

def tool(name):
    return str(jdk/name) if jdk else name

with tempfile.TemporaryDirectory() as tmp:
    main=[src/(n+'.java') for n in 'Card Capture Media Ridge Altimeter Halftone Trend Channel BleWire Upgrade Pairing Reading Session'.split()]
    run([tool('javac'),'-encoding','UTF-8','-d',tmp,*main,tap/'TagFlow.java',*here.glob('*Test.java')],check=True)
    java=[tool('java'),'-ea','-cp',tmp]
    run([*java,'dev.inkcard.link.CardTest',repo/'examples/lights/G00.IGP'],check=True)
    run([*java,'dev.inkcard.link.AltimeterTest'],check=True)
    run([*java,'dev.inkcard.link.TrendTest'],check=True)
    run([*java,'dev.inkcard.link.WindowTest'],check=True)
    run([*java,'dev.inkcard.link.ShelfTest'],check=True)
    ndef=Path(tmp)/'test.ndef'
    run([*java,'dev.inkcard.tap.FlowTest',ndef],check=True)
    peer=[sys.executable,'-B',here/'link_peer.py'] if '--firmware' in sys.argv else []
    run([*java,'dev.inkcard.link.LinkTest',repo/'firmware/tests/phone-wire.txt',*peer],check=True)
    if peer:
        exe=Path(tmp)/'tag-wire'
        run(['cc','-I.',here/'tag_wire.c','tag.c','badge_core.c','-lm','-o',exe],cwd=repo/'firmware/project/ap',check=True)
        with ndef.open('rb') as stream:
            run([exe],stdin=stream,check=True)
