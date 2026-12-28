"""Register the standalone C++20 physics project after VPC generates a solution."""
from pathlib import Path
import re
import sys

solution = Path(sys.argv[1])
data = solution.read_bytes().decode("utf-8")
guid = "{AB45E311-242D-4495-B549-930A9F0841BE}"
if guid in data:
    sys.exit(0)

nl = "\r\n" if "\r\n" in data else "\n"
project = [
    r'Project("{8BC9CEB8-8B4A-11D0-8D11-00A0C91BC942}") = "Volt", "vphysics_jolt\Volt.vcxproj", "' + guid + '"',
    "\tProjectSection(ProjectDependencies) = postProject",
]
for dep in re.findall(r' = "(?:tier1|tier2|mathlib)_win64", "[^"]+", "([^"]+)"', data):
    project.append(f"\t\t{dep} = {dep}")
project.extend(["\tEndProjectSection", "EndProject", ""])
start = data.index(nl + "Global" + nl) + len(nl)
data = data[:start] + nl.join(project) + data[start:]

section = "GlobalSection(ProjectConfigurationPlatforms) = postSolution" + nl
start = data.index(section) + len(section)
configs = []
for config in ("Release", "Debug"):
    if f"{config}|win64 = {config}|win64" not in data:
        raise SystemExit("Volt requires a VPC win64 solution")
    for key in ("ActiveCfg", "Build.0"):
        configs.append(f"\t\t{guid}.{config}|win64.{key} = Release|x64{nl}")
solution.write_bytes((data[:start] + "".join(configs) + data[start:]).encode("utf-8"))
