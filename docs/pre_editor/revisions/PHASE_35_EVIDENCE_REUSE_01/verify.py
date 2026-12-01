"""Verify the one authorized Phase 35 reuse decision and run the active READY verifier."""
import argparse
import hashlib
import importlib.util
import json
from pathlib import Path
import sys


ROOT = Path(__file__).resolve().parents[4]
PACKAGE = "docs/pre_editor/revisions/PHASE_35_EVIDENCE_REUSE_01"
BASE = "docs/pre_editor/active/EDITOR_COMPONENT_EXPOSURE_AUTHORING_02/verify.py"
BASE_SHA256 = "1af9893a4d8209ad8e9cfa89a3e128db17095b3e4ee5ad578f569c30c2fc4aed"
EDITOR_SHA256 = "de9c2ce8d3aac44749844932d64f5088988b6996459b9dd21a6f3c58d43f283d"


def require(value, reason):
    if not value:
        raise ValueError(reason)


def original_verifier():
    path = ROOT / BASE
    require(hashlib.sha256(path.read_bytes()).hexdigest() == BASE_SHA256, "Base verifier identity changed")
    spec = importlib.util.spec_from_file_location("pre_editor_component_v02", path)
    module = importlib.util.module_from_spec(spec)
    spec.loader.exec_module(module)
    return module


def load_ref(check, ref):
    return check.load(*check.reference(ref))


def verify(phase, assessment_path, matrix_path, spec_path):
    require(phase == "35", "This amendment exists only for Phase 35")
    base = original_verifier()
    check = base.Verifier()
    policy = check.discover(phase)
    route = check.load(base.SELECTOR)["phase_ready_amendments"][phase]
    require(route["path"] == PACKAGE + "/ACTIVATION.json", "Incorrect Phase 35 route")
    activation = load_ref(check, route)
    require(activation["phase"] == phase and activation["status"] == "ACTIVE_OWNER_AUTHORIZED"
            and activation["stage"] == "ready" and activation["executable_sha256"] == EDITOR_SHA256,
            "Wrong approval or phase scope")
    require(activation["base_activation"] == policy["activation"], "Base activation mismatch")
    require(check.reference(activation["verifier"])[0] == PACKAGE + "/verify.py", "Wrong amendment verifier")
    require(check.path(activation["verifier"]["path"]).resolve() == Path(__file__).resolve(), "Wrong verifier path")
    for ref in activation["contracts"]:
        check.reference(ref)
    owner = load_ref(check, activation["owner"])
    require(owner["owner_disposition"] == "APPROVED_WITH_DOCUMENTED_EXCEPTIONS" and owner["F_OWNER"] == "PASS"
            and owner["executable"]["sha256"] == EDITOR_SHA256, "Final Owner decision or Editor identity differs")
    require(hashlib.sha256(check.path(owner["executable"]["path"]).read_bytes()).hexdigest() == EDITOR_SHA256,
            "Installed Editor differs from the Owner-reviewed executable")
    frozen = check.inputs(owner["reviewed_production_and_test_source_hashes"], "frozen Phase 35 inputs")
    prior = load_ref(check, owner["component_reuse_comparison"])
    expected_rows = {r["row_id"]: r for r in prior["rows"]}
    require(check.reference(activation["assessment"])[0] == assessment_path and
            check.reference(activation["matrix"])[0] == matrix_path, "Unregistered inventory or matrix")
    matrix = check.load(matrix_path)
    final_rows = {r["row_id"]: r for r in matrix["rows"]}
    ledger = load_ref(check, activation["row_review"])
    historical = {k for k, r in expected_rows.items() if r["status"] == "PENDING"}
    require(len(historical) == 19 and set(ledger["rows"]) == historical
            and set(final_rows) == historical | {"pilot-layout"}, "Coverage differs from the original 20 rows")
    require(final_rows["pilot-layout"] == expected_rows["pilot-layout"], "Final-binary Pilot Camera row changed")

    for group in ledger["groups"].values():
        original_delta = next(item for item in prior["reuse_comparison"] if item["matrix"] == group["original_matrix"])
        require(original_delta["row_ids"] == group["row_ids"] and
                set(original_delta["changed_inputs"]) == set(group["changed_inputs"]), "Incomplete intervening delta")
        for ref in group["subsequent_evidence"]:
            check.reference(ref)
        for name, change in group["changed_inputs"].items():
            require(change["archive"]["path"] != name and frozen[name] == change["final"] and
                    original_delta["changed_inputs"][name] == {"observed": change["archive"]["sha256"], "frozen": change["final"]},
                    "Historical and final source roles differ from approval")
            check.reference(change["archive"])
            check.bind(name, change["final"])

    for key, review in ledger["rows"].items():
        group = ledger["groups"][review["group"]]
        require(review["impact"].strip() and review["exception"].strip(), "Missing row decision: " + key)
        source_row = next(r for r in load_ref(check, group["original_matrix"])["rows"] if r["row_id"] == key)
        require(source_row["status"] == "PASS" and len(source_row["evidence"]) == 1, "Missing original PASS: " + key)
        source = source_row["evidence"][0]
        source_ref = {"path": source["path"], "sha256": source["sha256"]}
        require(source_ref == review["original_observation"], "Original observation differs: " + key)
        raw = load_ref(check, source_ref)
        envelope_ref = review["historical_envelope"]
        envelope = load_ref(check, envelope_ref)
        require(envelope["observed_on"] == "HISTORICAL_BINARY_ONLY" and
                envelope["original_observation"] == source_ref and envelope["original_source_inputs"] == source["candidate_inputs"],
                "Historical attribution differs: " + key)
        path_map = {}
        for path, sha in source["candidate_inputs"].items():
            if path in group["changed_inputs"]:
                archive = group["changed_inputs"][path]["archive"]
                require(archive["sha256"] == sha and frozen[path] != sha, "Incorrect historical bytes: " + path)
                path_map[archive["path"]] = sha
            else:
                require(frozen[path] == sha, "Unreviewed change: " + path)
                path_map[path] = sha
        claimed = final_rows[key]["evidence"]
        require(len(claimed) == 1 and claimed[0]["path"] == envelope_ref["path"]
                and claimed[0]["sha256"] == envelope_ref["sha256"]
                and claimed[0]["candidate_inputs"] == envelope["source_inputs"] == path_map
                and final_rows[key]["observed_on"] == "HISTORICAL_BINARY_ONLY",
                "Matrix lost the historical evidence identity: " + key)
        require((raw.get("binary") or raw.get("currentRelease")) == envelope["binary"]
                and envelope["binary"]["sha256"] != EDITOR_SHA256, "Wrong observation executable: " + key)
        pictures = raw["screenshots"]
        source_pictures = list(pictures.values()) if isinstance(pictures, dict) else pictures
        require(all(pic in source_pictures for pic in envelope["screenshots"]), "Unattributed screenshot: " + key)
        if "provider_readbacks" in raw:
            require(raw["source_inputs"] == source["candidate_inputs"] and
                    envelope["provider_readbacks"][key] == raw["provider_readbacks"][key],
                    "Provider observation changed: " + key)
        else:
            require(raw["changedSources"] == source["candidate_inputs"] and
                    envelope["provider_readbacks"][key]["effective"] == source_row["effective_readback"],
                    "Menu readback differs from the original reviewed row: " + key)
            for ref in (raw["visibleReadback"], raw["physicalInput"]):
                check.reference(ref)

    check.contract_records.update([route["path"], activation["row_review"]["path"], PACKAGE + "/verify.py"])
    check.contract_records.update(ref["path"] for ref in activation["contracts"])
    check.spec(spec_path, phase)
    result = base.verify("ready", phase, assessment_path, matrix_path, spec_path)
    check.unchanged()
    result["historical_acceptance_rows"] = sorted(historical)
    result["final_binary_rows"] = ["pilot-layout"]
    result["frozen_source_count"] = len(frozen)
    result["amendment"] = route
    result["contract_files"] = sorted(set(result["contract_files"]) | check.contract_records)
    # The executable was checked as an Owner-supplied identity during this approval.
    result["owner_reviewed_binary"] = owner["executable"]
    return result


if __name__ == "__main__":
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("stage", choices=["ready"])
    for flag in ("phase", "assessment", "matrix", "spec"):
        parser.add_argument("--" + flag, required=True)
    args = parser.parse_args()
    try:
        print(json.dumps(verify(args.phase, args.assessment, args.matrix, args.spec), indent=2))
    except (OSError, ValueError, KeyError, TypeError, StopIteration) as error:
        print(json.dumps({"result": "BLOCKED", "reason": str(error), "mutations": []}))
        sys.exit(1)
