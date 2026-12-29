"""Build and validate the Lee_FPS starter set in isolated UE projects."""
import argparse
import json
import os
from pathlib import Path
import shutil
import subprocess
import tempfile

root = Path(__file__).resolve().parent
if root.name != "Lee_FPS" or root.parent.name != "Content":
    raise RuntimeError("Run only from Content/Lee_FPS")
parser = argparse.ArgumentParser()
parser.add_argument("editor", type=Path)
parser.add_argument("lyra", type=Path)
parser.add_argument("gasp", type=Path)
parser.add_argument("--check-only", action="store_true")
args = parser.parse_args()
lyra, gasp = args.lyra.resolve()/"Content", args.gasp.resolve()/"Content"
plugins = ["PythonScriptPlugin", "IKRig", "ControlRig", "EditorScriptingUtilities"]

def run(stage, mode):
    project = stage/"Bake.uproject"
    project.write_text(json.dumps({"FileVersion": 3, "Plugins": [
        {"Name": n, "Enabled": True} for n in plugins]}))
    cmd = [str(args.editor.resolve()), str(project), "-run=pythonscript",
           "-script="+str(root/"bake.py"), "-unattended", "-nop4", "-nosplash",
           "-NullRHI", "-NoSound", "-NoAssetRegistryCache", "-stdout",
           "-FullStdOutLogOutput", "-NoCrashDialog"]
    proc = subprocess.run(cmd, env=dict(os.environ, LEE_MODE=mode),
                          stdout=subprocess.PIPE, stderr=subprocess.STDOUT)
    log = proc.stdout.decode("utf-8", errors="replace")
    for line in log.splitlines():
        if any(s in line for s in ("LogPython: ", "Success -", "Failure -", ": Error:")):
            print(line, flush=True)
    marker = {"bake": "BAKE_OK", "dodge": "DODGE_OK", "verify": "VERIFIED "}[mode]
    if proc.returncode or "LogPython: "+marker not in log:
        raise RuntimeError(log[-2000:])

def prepare(stage):
    content = stage/"Content"
    cfg = ['[CoreRedirects]', '+ObjectRedirects=(OldName="/Game/Characters/Heroes/Mannequin/Meshes/SKM_Quinn.SKM_Quinn",NewName="/Game/Lee_FPS/Characters/Manny/Meshes/SKM_Manny.SKM_Manny")', '+ClassRedirects=(OldName="/Script/LyraGame.PhysicalMaterialWithTags",NewName="/Script/PhysicsCore.PhysicalMaterial")']
    for name in (root/'lyra.txt').read_text().splitlines():
        if not name or '..' in name or ':' in name or name.startswith(('/', chr(92))): raise ValueError(name)
        dest = 'Lee_FPS/'+name.replace('Characters/Heroes/Mannequin/Animations/', 'Animations/Combat/').replace('Characters/Heroes/Mannequin/', 'Characters/Manny/')
        path = content/(dest+'.uasset')
        path.parent.mkdir(parents=True,exist_ok=True)
        shutil.copyfile(lyra/(name+'.uasset'),path)
        cfg.append(f'+PackageRedirects=(OldName="/Game/{name}",NewName="/Game/{dest}")')
    actions = Path("Characters/Heroes/Mannequin/Animations/Actions")
    (content/actions).mkdir(parents=True, exist_ok=True)
    for direction in ("Left", "Right", "Backward"):
        dash = actions/f"MM_Dash_{direction}.uasset"
        shutil.copyfile(lyra/dash, content/dash)
    (stage/'Config').mkdir()
    (stage/'Config/DefaultEngine.ini').write_text('\n'.join(cfg)+'\n')
    for d in ("Characters/UEFN_Mannequin","Characters/UE5_Mannequins"):
        shutil.copytree(gasp/d,content/d,ignore=shutil.ignore_patterns("ExperimentalStateMachineData","MotionMatchingData","Interactions"))

    run(stage, "bake")
    # Read the completed retargeted poses before rewriting bone tracks.
    run(stage, "dodge")

with tempfile.TemporaryDirectory(dir=root, prefix=".fps-") as folder:
    work = Path(folder)
    prepare(work)
    test = work/"Clean"
    output = test/"Content"/"Lee_FPS"
    shutil.copytree(work/"Content"/"Lee_FPS", output)
    run(test, "verify")
    if not args.check_only:
        # Never replace existing user assets.
        for d in output.iterdir():
            if (root/d.name).exists():
                raise FileExistsError(root/d.name)
        for d in output.iterdir():
            shutil.copytree(d, root/d.name)
