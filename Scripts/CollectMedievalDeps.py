"""Unreal commandlet Python: list every package the chapel kit meshes depend on (recursively).

Run against the source project with -run=pythonscript; writes MEDIEVAL_DEPS_JSON (default <repo>/Intermediate/MedievalDeps.json).
The list is used to build a slim project that only contains these packages, so the full editor starts quickly.
"""
import ast
import json
import os

import unreal

# Read the mesh list from the export script without executing it (it registers editor tick callbacks).
_source = os.path.join(os.path.dirname(os.path.abspath(__file__)), "ExportMedievalChapel.py")
with open(_source, encoding="utf-8") as _file:
    MESHES = next(ast.literal_eval(node.value) for node in ast.parse(_file.read()).body
                  if isinstance(node, ast.Assign) and getattr(node.targets[0], "id", "") == "MESHES")

OUT = os.environ.get("MEDIEVAL_DEPS_JSON", os.path.join(os.path.dirname(os.path.dirname(os.path.abspath(__file__))), "Intermediate", "MedievalDeps.json"))

registry = unreal.AssetRegistryHelpers.get_asset_registry()
registry.search_all_assets(True)
options = unreal.AssetRegistryDependencyOptions(include_soft_package_references=False, include_hard_package_references=True,
                                                include_searchable_names=False, include_soft_management_references=False,
                                                include_hard_management_references=False)

seen, stack = set(), [p for p in MESHES]
while stack:
    package = stack.pop()
    if package in seen:
        continue
    seen.add(package)
    for dependency in registry.get_dependencies(package, options) or []:
        dependency = str(dependency)
        if dependency.startswith("/Game/") and dependency not in seen:
            stack.append(dependency)

os.makedirs(os.path.dirname(OUT), exist_ok=True)
with open(OUT, "w", encoding="utf-8") as file:
    json.dump(sorted(seen), file, indent=1)
unreal.log(f"[MedievalDeps] {len(seen)} packages -> {OUT}")
