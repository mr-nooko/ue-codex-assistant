"""Assemble the editor plugin from two locally supplied Unreal Engine versions."""
import argparse
import hashlib
import json
from pathlib import Path
import subprocess
import tempfile


ROOT = Path(__file__).resolve().parent
DONOR_REVISION = "2f66b3f91297f7ad9261f18a70c836fa5472d645"


def digest(data):
    return hashlib.sha256(data).hexdigest()


def read_engine_file(spec, engine, donor):
    rel = spec["path"]
    parent = engine if spec["version"] == 58 else donor
    path = parent / rel
    if path.is_file():
        data = path.read_bytes()
    elif spec["version"] == 59 and (donor / ".git").exists():
        data = subprocess.check_output(["git", "-C", str(donor), "show", f"{DONOR_REVISION}:{rel}"])
    else:
        raise ValueError(f"Missing UE {spec['version']} source file: {rel}")
    if path.suffix.lower() not in {".png", ".ico"}:
        data = data.replace(b"\r\n", b"\n")
    if digest(data) != spec["sha256"]:
        raise ValueError(f"Source version mismatch: {rel} (UE {spec['version']})")
    for old, new in spec.get("substitutions", []):
        data = data.replace(old.encode(), new.encode())
    return data


def assemble_file(rel, rule, engine, donor):
    base = read_engine_file(rule["base"], engine, donor)
    if "operations" not in rule:
        return base
    sources = {"copy": base.splitlines(keepends=True)}
    if "other" in rule:
        sources["other"] = read_engine_file(rule["other"], engine, donor).splitlines(keepends=True)
    edits = ROOT / "edits" / (rel + ".inc")
    if edits.is_file():
        sources["insert"] = edits.read_bytes().replace(b"\r\n", b"\n").splitlines(keepends=True)
    chunks = []
    for operation in rule["operations"]:
        key, (start, end) = next(iter(operation.items()))
        chunks.extend(sources[key][start:end])
    result = b"".join(chunks)
    if digest(result) != rule["result"]:
        raise ValueError(f"Adaptation checksum mismatch: {rel}")
    return result


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("--engine", type=Path, required=True, help="UE 5.8.4 installation root")
    parser.add_argument("--donor", type=Path, required=True, help="UE 5.9.0-preview-2 source root")
    parser.add_argument("--output", type=Path, required=True, help="New plugin directory, normally Plugins/AIAssistant")
    args = parser.parse_args()
    output = args.output.resolve()
    if output.exists():
        parser.error("Output already exists. Choose a new directory to avoid overwriting an installed plugin.")
    output.parent.mkdir(parents=True, exist_ok=True)
    recipe = json.loads((ROOT / "recipe.json").read_text(encoding="utf-8"))
    with tempfile.TemporaryDirectory(dir=output.parent) as staging:
        plugin = Path(staging) / "AIAssistant"
        for rel, rule in recipe.items():
            data = assemble_file(rel, rule, args.engine, args.donor)
            dest = plugin / rel
            dest.parent.mkdir(parents=True, exist_ok=True)
            dest.write_bytes(data)
        overlay = ROOT / "overlay"
        for src in overlay.rglob("*"):
            if src.is_file():
                dest = plugin / src.relative_to(overlay)
                dest.parent.mkdir(parents=True, exist_ok=True)
                dest.write_bytes(src.read_bytes())
        plugin.rename(output)
    print(f"Plugin assembled: {output}")


if __name__ == "__main__":
    main()
