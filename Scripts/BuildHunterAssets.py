"""Build the optional player asset tool using local MacawGame build settings."""
from pathlib import Path
import subprocess
import sys

project = Path("HunterAssets.vcxproj")
settings = Path("MacawGame.vcxproj").read_text(encoding="utf-8-sig")
entry = r"Source\Game\Main.cpp"
if entry not in settings:
    raise RuntimeError("Regenerate the game project first.")
settings = settings.replace(entry, r"Scripts\HunterAssets.cpp")
settings = settings.replace("<TargetName>MacawGame", "<TargetName>HunterAssets")
settings = settings.replace(r"Intermediate\MacawGame", r"Intermediate\HunterAssets")
with project.open("x", encoding="utf-8") as f:
    f.write(settings)
try:
    subprocess.run([sys.argv[1] if len(sys.argv)>1 else "msbuild", str(project),
                    "/p:Configuration=Release", "/p:Platform=x64", "/p:BuildProjectReferences=false",
                    "/p:WholeProgramOptimization=false", "/p:PostBuildEventUseInBuild=false", "/v:m"], check=True)
finally:
    project.unlink()
