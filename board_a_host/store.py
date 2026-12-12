"""Persistent experiments, immutable source bytes, lineage, events and replay inputs."""

import sqlite3
import uuid
from pathlib import Path

from .common import CLASSES, MAX_BYTES, decode, encode, label, sha, utc

DDL = """
CREATE TABLE IF NOT EXISTS experiments_v61(
 id TEXT PRIMARY KEY, label TEXT NOT NULL, operation TEXT NOT NULL,
 created_utc TEXT NOT NULL, finished_utc TEXT, status TEXT NOT NULL,
 classification TEXT NOT NULL, configuration BLOB NOT NULL,
 firmware BLOB NOT NULL, acceptance BLOB NOT NULL, error TEXT,
 replay_of TEXT REFERENCES experiments_v61(id));
CREATE TABLE IF NOT EXISTS artifacts_v61(
 id TEXT PRIMARY KEY, experiment_id TEXT NOT NULL REFERENCES experiments_v61(id),
 role TEXT NOT NULL, name TEXT NOT NULL, media_type TEXT NOT NULL,
 classification TEXT NOT NULL, created_utc TEXT NOT NULL, sha256 TEXT NOT NULL,
 parents BLOB NOT NULL, content BLOB NOT NULL);
CREATE TABLE IF NOT EXISTS events_v61(
 experiment_id TEXT NOT NULL REFERENCES experiments_v61(id),
 sequence INTEGER NOT NULL, time_utc TEXT NOT NULL, kind TEXT NOT NULL,
 content BLOB NOT NULL, previous_hash TEXT NOT NULL, hash TEXT NOT NULL,
 PRIMARY KEY(experiment_id,sequence));
CREATE INDEX IF NOT EXISTS experiment_search_v61 ON experiments_v61(status,operation,created_utc);
"""


class Store:
    def __init__(self, path):
        self.path = str(path)
        self.db = sqlite3.connect(path, timeout=10)
        self.db.row_factory = sqlite3.Row
        self.db.execute("PRAGMA foreign_keys=ON")
        self.db.execute("PRAGMA journal_mode=WAL")
        self.db.executescript(DDL)

    def close(self):
        self.db.close()

    def __enter__(self):
        return self

    def __exit__(self, *args):
        self.close()

    def begin(
        self,
        name,
        operation,
        config,
        classification="calculated",
        firmware=None,
        criteria=None,
        replay_of=None,
    ):
        label(name)
        label(operation)
        if classification not in CLASSES:
            raise ValueError("classification")
        ident = str(uuid.uuid4())
        with self.db:
            self.db.execute(
                "INSERT INTO experiments_v61 VALUES (?,?,?,?,?,?,?,?,?,?,?,?)",
                (
                    ident,
                    name,
                    operation,
                    utc(),
                    None,
                    "running",
                    classification,
                    encode(config),
                    encode(firmware or {}),
                    encode(criteria or {}),
                    None,
                    replay_of,
                ),
            )
        self.event(
            ident,
            "started",
            {
                "configuration_sha256": sha(encode(config)),
                "firmware_sha256": sha(encode(firmware or {})),
                "acceptance_sha256": sha(encode(criteria or {})),
            },
        )
        return ident

    def event(self, ident, kind, value):
        label(kind)
        content = encode(value)
        with self.db:
            last = self.db.execute(
                "SELECT sequence,hash FROM events_v61 WHERE experiment_id=? ORDER BY sequence DESC LIMIT 1",
                (ident,),
            ).fetchone()
            seq = last["sequence"] + 1 if last else 0
            prev = last["hash"] if last else ""
            stamp = utc()
            digest = sha(encode([ident, seq, stamp, kind, sha(content), prev]))
            self.db.execute(
                "INSERT INTO events_v61 VALUES (?,?,?,?,?,?,?)",
                (ident, seq, stamp, kind, content, prev, digest),
            )
        return seq

    def artifact(
        self,
        ident,
        role,
        name,
        raw,
        classification="calculated",
        media_type="application/json",
        parents=(),
    ):
        label(role)
        label(name)
        if (
            classification not in CLASSES
            or type(raw) is not bytes
            or len(raw) > MAX_BYTES
        ):
            raise ValueError("artifact bounds or classification")
        for parent in parents:
            p = self.get_artifact(parent)
            if classification not in (p["classification"], "calculated"):
                raise ValueError("derived data cannot upgrade source classification")
        digest = sha(raw)
        stamp = utc()
        parents = list(parents)
        key = sha(encode([ident, role, name, classification, digest, parents]))
        with self.db:
            self.db.execute(
                "INSERT OR IGNORE INTO artifacts_v61 VALUES (?,?,?,?,?,?,?,?,?,?)",
                (
                    key,
                    ident,
                    role,
                    name,
                    media_type,
                    classification,
                    stamp,
                    digest,
                    encode(parents),
                    raw,
                ),
            )
        self.get_artifact(key)
        return key

    def get_artifact(self, key):
        r = self.db.execute("SELECT * FROM artifacts_v61 WHERE id=?", (key,)).fetchone()
        if r is None:
            raise ValueError("unknown artifact")
        r = dict(r)
        r["parents"] = decode(r["parents"])
        if (
            sha(r["content"]) != r["sha256"]
            or sha(
                encode(
                    [
                        r["experiment_id"],
                        r["role"],
                        r["name"],
                        r["classification"],
                        r["sha256"],
                        r["parents"],
                    ]
                )
            )
            != r["id"]
        ):
            raise ValueError("artifact integrity error")
        return r

    def finish(self, ident, status="completed", error=None, statistics=None):
        if status not in ("completed", "failed", "cancelled", "incomplete"):
            raise ValueError("terminal status")
        with self.db:
            result = self.db.execute(
                "UPDATE experiments_v61 SET finished_utc=?,status=?,error=? WHERE id=? AND status=?",
                (utc(), status, error, ident, "running"),
            )
            if result.rowcount != 1:
                raise ValueError("experiment already terminal or missing")
        artifacts = [
            row[0]
            for row in self.db.execute(
                "SELECT id FROM artifacts_v61 WHERE experiment_id=? ORDER BY id",
                (ident,),
            )
        ]
        self.event(
            ident,
            status,
            {"error": error, "statistics": statistics or {}, "artifact_ids": artifacts},
        )

    def get(self, ident, include_content=False):
        row = self.db.execute(
            "SELECT * FROM experiments_v61 WHERE id=?", (ident,)
        ).fetchone()
        if row is None:
            raise ValueError("unknown experiment")
        out = dict(row)
        for key in ("configuration", "firmware", "acceptance"):
            out[key] = decode(out[key])
        out["artifacts"] = []
        for (key,) in self.db.execute(
            "SELECT id FROM artifacts_v61 WHERE experiment_id=? ORDER BY created_utc,id",
            (ident,),
        ):
            a = self.get_artifact(key)
            if not include_content:
                a.pop("content")
            out["artifacts"].append(a)
        out["events"] = []
        prev = ""
        for seq, r in enumerate(
            self.db.execute(
                "SELECT * FROM events_v61 WHERE experiment_id=? ORDER BY sequence",
                (ident,),
            )
        ):
            e = dict(r)
            digest = sha(
                encode(
                    [
                        ident,
                        e["sequence"],
                        e["time_utc"],
                        e["kind"],
                        sha(e["content"]),
                        prev,
                    ]
                )
            )
            if (
                seq != e["sequence"]
                or e["previous_hash"] != prev
                or e["hash"] != digest
            ):
                raise ValueError("event chain integrity error")
            prev = e["hash"]
            e["content"] = decode(e["content"])
            out["events"].append(e)
        if (
            not out["events"]
            or out["events"][0]["kind"] != "started"
            or out["events"][0]["content"].get("configuration_sha256")
            != sha(encode(out["configuration"]))
        ):
            raise ValueError("configuration/start event integrity error")
        initial = out["events"][0]["content"]
        if initial.get("firmware_sha256") != sha(
            encode(out["firmware"])
        ) or initial.get("acceptance_sha256") != sha(encode(out["acceptance"])):
            raise ValueError("experiment metadata integrity error")
        tail = out["events"][-1]
        if out["status"] != "running" and (
            tail["kind"] != out["status"] or out["finished_utc"] is None
        ):
            raise ValueError("terminal status/event integrity error")
        if out["status"] != "running" and tail["content"].get("artifact_ids") != sorted(
            a["id"] for a in out["artifacts"]
        ):
            raise ValueError("terminal artifact manifest integrity error")
        if out["status"] == "running" and any(
            e["kind"] in ("completed", "failed", "cancelled", "incomplete")
            for e in out["events"]
        ):
            raise ValueError("running status has terminal event")
        return out

    def history(self, query="", status=None, limit=250):
        if type(limit) is not int or not 1 <= limit <= 5000:
            raise ValueError("limit")
        if status is not None and status not in (
            "running",
            "completed",
            "failed",
            "cancelled",
            "incomplete",
        ):
            raise ValueError("status")
        pattern = (
            "%"
            + query.replace("\\", "\\\\").replace("%", "\\%").replace("_", "\\_")
            + "%"
        )
        return [
            dict(r)
            for r in self.db.execute(
                "SELECT id,label,operation,status,classification,created_utc,finished_utc,error FROM experiments_v61 WHERE (label LIKE ? ESCAPE '\\' OR operation LIKE ? ESCAPE '\\') AND (? IS NULL OR status=?) ORDER BY created_utc DESC LIMIT ?",
                (pattern, pattern, status, status, limit),
            )
        ]

    def audit(self):
        errors = []
        n = 0
        for (ident,) in self.db.execute("SELECT id FROM experiments_v61"):
            n += 1
            try:
                self.get(ident)
            except (ValueError, TypeError) as e:
                errors.append({"experiment": ident, "error": str(e)})
        return {
            "valid": not errors,
            "experiments": n,
            "errors": errors,
            "authentication": "hash integrity only; not external tamper authentication",
        }

    def export(self, ident, directory):
        dest = Path(directory)
        dest.mkdir(parents=True, exist_ok=False)
        manifest = self.get(ident)
        for i, a in enumerate(manifest["artifacts"]):
            raw = self.get_artifact(a["id"])["content"]
            suffix = {
                "application/json": ".json",
                "text/csv": ".csv",
                "text/plain": ".txt",
            }.get(a["media_type"], ".bin")
            name = f"{i:03d}-{a['role'].replace('/', '_').replace('..', '_')}{suffix}"
            (dest / name).write_bytes(raw)
            a["file"] = name
        (dest / "experiment.json").write_bytes(encode(manifest))
        return str(dest)

    def side_by_side(self, left, right):
        a = self.get(left)
        b = self.get(right)
        return {
            "left": a,
            "right": b,
            "same_operation": a["operation"] == b["operation"],
            "same_configuration": a["configuration"] == b["configuration"],
            "same_result_hashes": [
                x["sha256"] for x in a["artifacts"] if x["role"] == "result"
            ]
            == [x["sha256"] for x in b["artifacts"] if x["role"] == "result"],
        }
