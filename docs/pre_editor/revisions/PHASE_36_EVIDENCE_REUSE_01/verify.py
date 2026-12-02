"""Verify the Owner-authorized Phase 36 row decisions, then run the unmodified READY gate."""
import argparse
import hashlib
import importlib.util
import json
from pathlib import Path
import sys

ROOT = Path(__file__).resolve().parents[4]
PACKAGE = "docs/pre_editor/revisions/PHASE_36_EVIDENCE_REUSE_01"
BASE = "docs/pre_editor/active/EDITOR_COMPONENT_EXPOSURE_AUTHORING_02/verify.py"
BASE_SHA = "1af9893a4d8209ad8e9cfa89a3e128db17095b3e4ee5ad578f569c30c2fc4aed"
FINAL = "7c444c93ce01b39b5c61afc434f04ce1b7a020e8f7b617649f0cad4203758abf"


def require(condition, message):
    if not condition:
        raise ValueError(message)


def references(value):
    if isinstance(value, list):
        for item in value:
            yield from references(item)
    elif isinstance(value, dict):
        if "path" in value and "sha256" in value:
            yield (value["path"], value["sha256"])
        for item in value.values():
            yield from references(item)


def verify(phase, assessment, matrix, spec):
    require(phase == "36", "Only Phase 36 is admitted")
    base_path = ROOT / BASE
    require(hashlib.sha256(base_path.read_bytes()).hexdigest() == BASE_SHA, "Base verifier changed")
    imported = importlib.util.spec_from_file_location("phase36_base_component", base_path)
    base = importlib.util.module_from_spec(imported)
    imported.loader.exec_module(base)
    check = base.Verifier()
    policy = check.discover(phase)
    def record(ref):
        return check.load(*check.reference(ref))

    selector = check.load(base.SELECTOR)
    route = selector["phase_ready_amendments"][phase]
    activation = record(route)
    require(route["path"] == PACKAGE + "/ACTIVATION.json" and activation["phase"] == phase
            and activation["stage"] == "ready" and activation["status"] == "ACTIVE_OWNER_AUTHORIZED"
            and activation["base_activation"] == policy["activation"], "Phase-specific authority mismatch")
    require(check.reference(activation["verifier"])[0] == PACKAGE + "/verify.py", "Verifier identity mismatch")
    previous = record(activation["previous_selector"])
    expected = dict(previous.get("phase_ready_amendments", {}), **{phase: route})
    require(selector == dict(previous, phase_ready_amendments=expected), "Unexpected policy change")
    for ref in activation["contracts"]:
        check.contract_records.add(check.reference(ref)[0])
    owner = record(activation["owner"])
    require(owner["F_OWNER"] == "PASS" and owner["owner_disposition"] == "APPROVED_WITH_DOCUMENTED_EXCEPTIONS"
            and owner["authority"] == "APPROVE PRE_EDITOR PHASE 36" and owner["reuse_authority"] == "Authorize Phase 36–only evidence reuse"
            and owner["executable"]["sha256"] == FINAL, "Owner approval or reuse decision missing")
    require(hashlib.sha256(check.path(owner["executable"]["path"]).read_bytes()).hexdigest() == FINAL,
            "Installed executable differs from the reviewed Editor")
    frozen = check.inputs(owner["reviewed_sources"], "frozen reviewed sources")
    original_inventory = record(activation["original_inventory"])["inventory"]
    inventory = record(activation["assessment"])["inventory"]
    require(original_inventory == inventory and activation["assessment"]["path"] == assessment
            and activation["matrix"]["path"] == matrix, "Frozen inventory or matrix changed")
    rows = {r["row_id"]: r for r in record(activation["matrix"])["rows"]}
    ledger = record(activation["row_review"])
    require(len(rows) == 20 and set(rows) == set(ledger["rows"]), "Missing or extra component coverage")
    historical = {r["row_id"]: r for r in record(activation["original_lights"])["rows"]}
    require(len(historical) == 13 and all(r["status"] == "PASS" for r in historical.values()), "Original light evidence incomplete")
    groups = ledger["groups"]
    require(set(groups) == {"directional-point", "spot", "world-resolution", "sample-edit", "final-default"}, "Unexpected source groups")
    results = {}
    for name, group in groups.items():
        raw = record(group["record"])
        mapped = {}
        for path, original in group["original_inputs"].items():
            require(path in frozen, "Missing reviewed source " + path)
            if original != frozen[path]:
                change = group["changed_inputs"][path]
                archived, digest = check.reference(change["archive"])
                require(archived != path and digest == original and change["frozen"] == frozen[path], "Historical source mismatch " + path)
                mapped[archived] = original
            else:
                mapped[path] = original
        require(set(group["changed_inputs"]) == {p for p, d in group["original_inputs"].items() if frozen[p] != d}
                and mapped == group["source_locations"], "Incomplete source comparison " + name)
        for ref in group["subsequent_evidence"]:
            check.reference(ref)
        results[name] = (raw, mapped, set(references(raw)))

    for key, decision in ledger["rows"].items():
        require(rows[key]["status"] == "PASS", "Missing original coverage " + key)
        group_names = {c["group"] for c in decision["claims"]}
        expected_groups = ({"spot"} if key.startswith("spot-") else {"directional-point"}) if key in historical else (
            {"sample-edit", "final-default"} if key == "authored-msaa" else {"world-resolution"})
        require(group_names == expected_groups and len(rows[key]["evidence"]) == len(expected_groups) == len(decision["claims"]),
                "Incorrect evidence route " + key)
        for claim, evidence in zip(decision["claims"], rows[key]["evidence"]):
            group = groups[claim["group"]]
            raw, mapped, raw_refs = results[claim["group"]]
            env = record(claim["envelope"])
            require(claim["impact"].strip() and evidence["path"] == claim["envelope"]["path"] and evidence["sha256"] == claim["envelope"]["sha256"]
                    and env["row_ids"] == [key] and env["source_inputs"] == evidence["candidate_inputs"] == mapped
                    and env["original_source_inputs"] == group["original_inputs"] and env["original_observation"] == claim["original_observation"] == group["record"]
                    and env["binary"] == group["binary"] and env["provider_readbacks"][key] == claim["provider_readback"]
                    and env["observed_claims"] == [claim["claim"]] and env["screenshots"] == claim["screenshots"], "Observation changed " + key)
            require(env["observed_on"] == claim["attribution"] ==
                    ("OWNER_REVIEWED_BINARY" if env["binary"]["sha256"] == FINAL else "HISTORICAL_BINARY_ONLY"), "Wrong executable attribution " + key)
            require(all((pic["path"], pic["sha256"]) in raw_refs for pic in env["screenshots"]), "Unattributed screenshot " + key)
            for ref in claim["support"]:
                check.reference(ref)
            if key in historical:
                orig = historical[key]["evidence"][0]
                require(orig["candidate_inputs"] == raw["source_inputs"] == group["original_inputs"] and
                        orig["path"] == group["record"]["path"] and orig["sha256"] == group["record"]["sha256"] and
                        raw["binary"] == env["binary"] and raw["provider_readbacks"][key] == env["provider_readbacks"][key],
                        "Original light observation changed " + key)
            elif claim["group"] == "world-resolution":
                session = record(raw["observed"]["workspace"]["session"])
                require(session["sha256"] == env["binary"]["sha256"], "Wrong World Settings binary")
            elif claim["group"] == "final-default":
                require(raw["ordinaryRelease"] == env["binary"] and [raw["scenes"][n]["displayedMSAA"] for n in
                        ("fresh", "explicit", "workspace", "legacy-empty")] == [4, 8, 16, 16], "Default or legacy MSAA evidence changed")
            else:
                require(any(item["check"] == "independent-msaa" and item["observation"] == claim["claim"] for item in raw["observations"]),
                        "Original 8-to-16 edit missing")
    check.contract_records.update([route["path"], activation["row_review"]["path"], PACKAGE + "/verify.py"])
    check.spec(spec, phase)
    result = base.verify("ready", phase, assessment, matrix, spec)
    check.unchanged()
    result.update(reviewed_rows=len(rows), historical_only_rows=sorted(set(rows)-{"authored-msaa"}),
                  mixed_evidence_rows=["authored-msaa"], original_observations=21, reviewed_executable=owner["executable"], amendment=route)
    return result


if __name__ == "__main__":
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("stage", choices=["ready"])
    for key in ("phase", "assessment", "matrix", "spec"):
        parser.add_argument("--" + key, required=True)
    arguments = parser.parse_args()
    try:
        print(json.dumps(verify(arguments.phase, arguments.assessment, arguments.matrix, arguments.spec), indent=2))
    except (ValueError, KeyError, OSError, TypeError) as error:
        print(json.dumps({"result": "BLOCKED", "reason": str(error), "mutations": []}))
        sys.exit(1)
