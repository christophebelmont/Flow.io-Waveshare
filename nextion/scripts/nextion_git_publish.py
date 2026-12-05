#!/usr/bin/env python3
"""Publish validated HMI-first Nextion artifacts to the current GitHub branch.

A failed push leaves the new commit and all checked artifacts on disk.
No daemon, no force push, no publication from CI.
"""
from __future__ import annotations

import json
import os
from pathlib import Path
import re
import subprocess

import auto_nextion_sync as tracking

MODELS = ("NX4832K035_011", "NX8048P050_011", "NX8048P070_011")
HMI_MODELS = MODELS[:2]
AUTO_SUBJECT = "build(nextion): auto-publish validated HMI, sources and TFTs"


class PublicationError(RuntimeError):
    """User-actionable GitHub publication failure."""


def _is_ci() -> bool:
    return os.environ.get("GITHUB_ACTIONS", "").lower() == "true"


def _github_origin(url: str) -> bool:
    """Accept a GitHub Flow.io repository without hard-coding its owner."""
    return bool(re.fullmatch(
        r"(?:https://(?:[^/@]+@)?github[.]com/|"
        r"git@github[.]com:|ssh://git@github[.]com/)"
        r"[A-Za-z0-9][A-Za-z0-9-]*/Flow[.]io-Waveshare(?:[.]git)?/?",
        url.strip(), re.IGNORECASE))


def _failure_hint(detail: str) -> str:
    msg = detail.lower()
    if any(s in msg for s in ("non-fast-forward", "fetch first", "stale info",
                               "rejected", "failed to push some refs")):
        return ("La branche GitHub contient des modifications non récupérées "
                "ou refuse le push. Exécuter git fetch origin, examiner les "
                "commits distants, puis intégrer les changements sans forcer "
                "(git pull --rebase origin BRANCHE, si approprié).")
    if any(s in msg for s in ("authentication failed", "permission denied (publickey)",
                               "could not read username", "terminal prompts disabled",
                               "403", "write access to repository not granted")):
        return ("Authentification GitHub ou droit d'écriture absent. Vérifier "
                "Git Credential Manager / token GitHub ou la clé SSH du dépôt.")
    if any(s in msg for s in ("could not resolve host", "network is unreachable",
                               "unable to access", "connection timed out",
                               "connection refused")):
        return ("Connexion réseau à GitHub indisponible. Réessayer après "
                "rétablissement de la connexion ; le commit reste local.")
    if "unable to auto-detect email address" in msg or "please tell me who you are" in msg:
        return ("Identité Git absente. Configurer git config user.name et "
                "git config user.email pour ce dépôt.")
    if "cannot lock ref" in msg or "index.lock" in msg:
        return ("Git est verrouillé par une autre opération. Terminer l'autre "
                "commande Git puis relancer.")
    return ("Consulter la sortie Git précédente. Aucun fichier validé n'a "
            "été supprimé. Résoudre le problème puis relancer pio run -e nextion.")


def _redact(value: str) -> str:
    value = re.sub(r"https?://[^/\s@]+@", "https://***@", value)
    value = re.sub(r"(gh[pousr]_[A-Za-z0-9_]+)", "***", value)
    return value[-1300:]


def _git(root: Path, *args: str) -> str:
    try:
        process = subprocess.run(
            ["git", "-C", str(root), *args],
            text=True, stdout=subprocess.PIPE, stderr=subprocess.PIPE,
            check=False)
    except FileNotFoundError as error:
        raise PublicationError(
            "Git introuvable. Installer Git et relancer pio run -e nextion. "
            "Les HMI/TFT restent disponibles localement.") from error
    if process.returncode:
        detail = process.stderr.strip() or process.stdout.strip()
        raise PublicationError(
            f"GitHub : échec de git {args[0]} (code {process.returncode}). "
            f"{_failure_hint(detail)} Détail : {_redact(detail)}")
    return process.stdout.strip()


def _artifact_paths(version: str) -> list[str]:
    release = f"nextion/releases/{version}"
    result = []
    for model in HMI_MODELS:
        result.extend((
            f"{release}/FlowIO_Nextion_{model}-{version}.HMI",
            f"nextion/tests/{model}/{version}/source",
            f"nextion/tests/{model}/{version}/editor-sync.json",
        ))
    for model in MODELS:
        name = f"FlowIO_Nextion_{model}-{version}.tft"
        result.append(f"{release}/{name}")
    # binary/ is entirely generated. Only canonical Nextion sources and
    # release artifacts may enter Git, never their HTTP export copies.
    return result


def _sha(path: Path) -> str:
    return tracking.sha(path)


def _verify(root: Path, version: str) -> None:
    """Reject stale builds and old receipts before any git mutation."""
    for model in HMI_MODELS:
        receipt = tracking.load(root, model)
        if not receipt or receipt["import_format"] != tracking.FORMAT:
            raise PublicationError(
                f"Vérification {model} : reçu HMI-first absent ou ancien. "
                "Relancer la compilation complète avant publication.")
        if receipt["hmi_sha256"] != _sha(tracking.hmi_path(root, model)):
            raise PublicationError(
                f"Vérification {model} : le HMI a changé après la compilation. "
                "Enregistrer le HMI et relancer pio run -e nextion.")
        if receipt["source_sha256"] != tracking.fingerprint(root, model):
            raise PublicationError(
                f"Vérification {model} : les sources nxwright ont changé depuis "
                "la validation. Relancer la compilation, sans écrasement.")
    try:
        manifest = json.loads((root / "binary/manifest.json").read_text(encoding="utf-8"))
        entries = [e for e in manifest["artifacts"]["nextion"]
                   if e.get("version") == version]
    except (OSError, ValueError, KeyError, TypeError) as error:
        raise PublicationError(
            "Vérification OTA : manifeste binary/manifest.json absent ou "
            "invalide. Réexécuter la compilation Nextion.") from error
    for model in MODELS:
        name = f"FlowIO_Nextion_{model}-{version}.tft"
        release = root / "nextion/releases" / version / name
        binary = root / "binary" / name
        matches = [e for e in entries if e.get("display_compatibility") == model]
        if len(matches) != 1 or not release.is_file() or not binary.is_file():
            raise PublicationError(
                f"Vérification OTA : TFT {model} absent ou doublon dans "
                "le manifeste. Aucun push n'a été tenté.")
        item = matches[0]
        if (item.get("path") != name
                or item.get("sha256") != _sha(release)
                or item.get("sha256") != _sha(binary)
                or item.get("size") != release.stat().st_size
                or item.get("size") != binary.stat().st_size):
            raise PublicationError(
                f"Vérification OTA : SHA-256/taille incohérents pour {model}. "
                "Aucun push n'a été tenté.")


def _can_publish(root: Path, branch: str) -> bool:
    """Best-effort, non-interactive write preflight, without changing any refs.

    A dry-run is not a permission guarantee: branch protection and races can
    still reject the real push, which must continue to report a hard failure.
    """
    head = _git(root, "rev-parse", "--short=12", "HEAD")
    probe_ref = f"refs/heads/flowio-nextion-write-check-{head}"
    env = os.environ.copy()
    env.update(GIT_TERMINAL_PROMPT="0", GCM_INTERACTIVE="never",
               SSH_ASKPASS_REQUIRE="never")
    # SSH must not display a passphrase or host-confirmation prompt.
    # Preserve a custom GIT_SSH_COMMAND, if supplied by the user.
    if "GIT_SSH_COMMAND" not in env:
        env["GIT_SSH_COMMAND"] = "ssh -o BatchMode=yes -o StrictHostKeyChecking=yes"
    try:
        result = subprocess.run(
            ["git", "-C", str(root), "-c", "credential.interactive=never",
             "push", "--dry-run", "--porcelain", "origin",
             f"HEAD:{probe_ref}"],
            env=env, text=True, capture_output=True, check=False,
            timeout=15)
    except (OSError, subprocess.TimeoutExpired) as error:
        print("[NEXTION GitHub] Mode local : droits de publication non confirmés "
              f"({type(error).__name__}). Aucun commit ni push automatique.",
              flush=True)
        return False
    if result.returncode:
        # A clone of a public repository is usually read-only. Network failure
        # and missing credentials are equally non-fatal for local compilation.
        print("[NEXTION GitHub] Mode local (lecture seule/hors ligne) : "
              "pré-vérification du push refusée. Aucun commit ni push. "
              f"{_redact(result.stderr.strip() or result.stdout.strip())}",
              flush=True)
        return False
    print("[NEXTION GitHub] Vérification non interactive des droits : OK "
          "(push réel toujours contrôlé).", flush=True)
    return True


def _manifest_nextion_entries(raw: str, version: str) -> list[dict] | None:
    """Compare only Nextion payload, excluding ESP32/SPiFFS and timestamps."""
    try:
        entries = json.loads(raw)["artifacts"]["nextion"]
        if not isinstance(entries, list):
            return None
        identity_fields = ("version", "display_compatibility", "path",
                           "sha256", "size", "target", "kind", "route")
        return sorted(
            ({field: entry.get(field) for field in identity_fields}
             for entry in entries if entry.get("version") == version),
            key=lambda entry: (entry.get("display_compatibility") or "",
                               entry.get("path") or ""),
        )
    except (ValueError, KeyError, TypeError, AttributeError):
        return None


def _manifest_other_entries(raw: str, version: str) -> dict | None:
    """Identify unrelated releases without time-only manifest fields."""
    try:
        catalog = json.loads(raw)["artifacts"]
        if not isinstance(catalog, dict):
            return None
        return {
            "other_categories": {name: entries for name, entries in catalog.items()
                                 if name != "nextion"},
            "other_nextion_versions": [
                entry for entry in catalog["nextion"]
                if entry.get("version") != version
            ],
        }
    except (ValueError, KeyError, TypeError, AttributeError):
        return None


def _git_manifest_entries(root: Path, ref: str,
                          version: str) -> list[dict] | None:
    result = subprocess.run(
        ["git", "-C", str(root), "show", f"{ref}:binary/manifest.json"],
        text=True, capture_output=True, check=False)
    if result.returncode:
        return None
    return _manifest_nextion_entries(result.stdout, version)


def _unpublished_nextion_changes(root: Path, branch: str,
                                paths: list[str], version: str) -> bool:
    """Only HMI, nxwright receipts and TFTs authorize Nextion publication.

    The live HTTP OTA manifest is regenerated after every build; it must
    NEVER be used to decide whether to create a Git commit or push.
    """
    if _git(root, "status", "--porcelain", "--untracked-files=all",
            "--", *paths):
        return True
    head_sha = _git(root, "rev-parse", "HEAD")
    upstream = subprocess.run(
        ["git", "-C", str(root), "rev-parse", "--verify",
         f"refs/remotes/origin/{branch}"],
        text=True, capture_output=True, check=False)
    if upstream.returncode:
        return False
    remote_sha = upstream.stdout.strip()
    if head_sha == remote_sha:
        return False
    base = subprocess.run(
        ["git", "-C", str(root), "merge-base", remote_sha, head_sha],
        text=True, capture_output=True, check=False)
    if base.returncode or not base.stdout.strip():
        print("[NEXTION GitHub] Historiques sans ancêtre commun : "
              "publication automatique ignorée.", flush=True)
        return False
    common = base.stdout.strip()
    if common == head_sha:
        return False
    return bool(_git(root, "diff", "--name-only", common, head_sha,
                     "--", *paths))


def publish(root: Path, version: str = "7.0.0") -> str | None:
    """Commit only HMI-derived files, never the regenerated HTTP manifest."""
    if _is_ci():
        print("[NEXTION GitHub] CI : lecture seule, aucun commit/push automatique.",
              flush=True)
        return None

    _verify(root, version)
    try:
        # --show-prefix is empty exactly at a worktree root. Unlike
        # --show-toplevel, it does not roundtrip a Unicode filesystem path
        # through Git's text encoding, which differs on Windows/macOS hosts.
        inside_worktree = _git(root, "rev-parse", "--is-inside-work-tree")
        relative_prefix = _git(root, "rev-parse", "--show-prefix")
    except PublicationError as exc:
        raise PublicationError(
            "Publication impossible : ce projet n'est pas un dépôt Git local "
            "valide. Utiliser un clone du dépôt Flow.io-Waveshare. "
            + str(exc)) from exc
    if inside_worktree != "true" or relative_prefix:
        raise PublicationError(
            "Publication impossible : dépôt Git inattendu ou dossier parent "
            "non sélectionné. Ouvrir la racine du dépôt Flow.io-Waveshare.")
    try:
        branch = _git(root, "symbolic-ref", "--quiet", "--short", "HEAD")
    except PublicationError as error:
        raise PublicationError(
            "Publication impossible : HEAD détachée (aucune branche locale "
            "active). Se placer sur dev ou une branche de travail avant "
            "de relancer pio run -e nextion.") from error
    # Git may use pushurl or URL rewrites instead of the fetch URL. Validate
    # the effective destination and reject multi-target automatic publication.
    destinations = _git(root, "remote", "get-url", "--push", "--all", "origin").splitlines()
    if len(destinations) != 1 or not _github_origin(destinations[0]):
        raise PublicationError(
            "Publication bloquée : origin doit avoir une seule URL de push "
            "vers un dépôt github.com/<propriétaire>/Flow.io-Waveshare "
            "en HTTPS ou SSH. Vérifier git remote get-url --push --all origin. "
            "Aucun commit ni push n'a été effectué.")

    paths = _artifact_paths(version)
    if not _unpublished_nextion_changes(root, branch, paths, version):
        print("[NEXTION GitHub] Aucun changement Nextion à publier.", flush=True)
        return None
    # Authorization must be tested BEFORE staging or creating a local commit.
    # An ordinary read-only clone remains fully usable without GitHub login.
    if not _can_publish(root, branch):
        return None

    # Never force-add generated HTTP copies or their manifest.
    _git(root, "add", "-A", "--", *paths)
    changed = _git(root, "diff", "--cached", "--name-only", "--", *paths)
    if changed:
        # --only excludes any unrelated changes that a developer staged
        # before compiling (firmware C++, other binaries, local config, etc).
        _git(root, "commit", "--only", "-m", AUTO_SUBJECT, "--", *paths)
        print(f"[NEXTION GitHub] Commit créé sur {branch} : "
              f"{_git(root, 'rev-parse', '--short', 'HEAD')}.", flush=True)
    else:
        # A previous push can have failed, or a developer may have committed
        # the validated HMI manually before compiling. In either case, push
        # pending commits ONLY when they contain Nextion artifact changes.
        # Fully synchronized cache hits must remain fast and offline.
        head_sha = _git(root, "rev-parse", "HEAD")
        upstream = subprocess.run(
            ["git", "-C", str(root), "rev-parse", "--verify",
             f"refs/remotes/origin/{branch}"],
            text=True, capture_output=True, check=False)
        if upstream.returncode == 0:
            remote_sha = upstream.stdout.strip()
            if remote_sha == head_sha:
                print("[NEXTION GitHub] Version déjà publiée, aucun push nécessaire.",
                      flush=True)
                return None
            delta = _git(root, "diff", "--name-only", remote_sha,
                         head_sha, "--", *paths)
            if not delta:
                print("[NEXTION GitHub] Aucun nouveau HMI/TFT à publier.",
                      flush=True)
                return None
        print("[NEXTION GitHub] Commit(s) Nextion locaux non publiés détectés, "
              "nouvelle tentative de push.", flush=True)

    commit = _git(root, "rev-parse", "--short", "HEAD")
    try:
        _git(root, "push", "origin", f"HEAD:refs/heads/{branch}")
    except PublicationError as error:
        raise PublicationError(
            f"Compilation réussie et commit local {commit} conservé, MAIS "
            f"publication GitHub échouée sur {branch}. {error} "
            "Après correction, relancer pio run -e nextion pour réessayer.")
    print(f"[NEXTION GitHub] PUBLICATION RÉUSSIE : origin/{branch} "
          f"(commit {commit}).", flush=True)
    return commit



def prepare_release(stages, base_manifest, destination):
    """Assemble a phase 6 package, without touching a working release."""
    import shutil
    from hmi_reference import VERSION, _asset_name, source_fingerprints
    destination = Path(destination)
    if destination.exists():
        raise PublicationError("Le dossier de publication doit être neuf")
    manifest = json.loads(Path(base_manifest).read_text(encoding="utf-8"))
    if manifest.get("schema") != "flowio.firmware-manifest.v2":
        raise PublicationError("Schéma manifeste inconnu")
    entries = manifest["artifacts"]["nextion"]
    models = {}
    tfts = {}
    for folder in stages:
        folder = Path(folder)
        fabrication = folder / "fabrication.json"
        receipt = json.loads(fabrication.read_text(encoding="utf-8"))
        ota = json.loads((folder / "ota-review.json").read_text(encoding="utf-8"))
        model = receipt["model"]
        if model not in HMI_MODELS or model in models:
            raise PublicationError("Deux familles HMI distinctes requises")
        master = _asset_name(model, "HMI")
        if (ota["status"] != "OTA_ARTIFACTS_VERIFIED" or ota["model"] != model
                or ota["fabrication_sha256"] != _sha(fabrication)
                or ota["approved_hmi_sha256"] != receipt["artifacts"][master]["sha256"]
                or receipt["extracted_files"] != source_fingerprints(folder / "extracted")):
            raise PublicationError("Reçu HMI/TFT ou archive périmé")
        expected = (model,) if model == HMI_MODELS[0] else MODELS[1:]
        required = {master, *(_asset_name(m, "tft") for m in expected),
                    f"previews/{model}-{receipt['page']}.png"}
        if set(receipt["artifacts"]) != required or not re.fullmatch(r"[A-Za-z0-9_-]+", receipt["page"]):
            raise PublicationError("Inventaire de fabrication invalide")
        for name, record in receipt["artifacts"].items():
            file = folder / name
            if file.stat().st_size != record["size"] or _sha(file) != record["sha256"]:
                raise PublicationError(f"Artefact modifié : {name}")
        if set(ota["tfts"]) != set(expected):
            raise PublicationError("Modèles TFT incomplets")
        for target in expected:
            name = _asset_name(target, "tft")
            if ota["tfts"][target] != {"file": name, **receipt["artifacts"][name]}:
                raise PublicationError(f"TFT non apparié : {name}")
            tfts[target] = (folder / name, ota["tfts"][target])
        models[model] = folder
    if set(models) != set(HMI_MODELS) or set(tfts) != set(MODELS):
        raise PublicationError("Deux HMI et trois TFT vérifiés requis")
    current = [e for e in entries if e.get("version") == VERSION]
    if not current:
        for model in MODELS:
            previous = [e for e in entries if e.get("display_compatibility") == model]
            if not previous:
                raise PublicationError(f"Modèle absent du manifeste : {model}")
            entry = dict(previous[-1], version=VERSION, path=_asset_name(model, "tft"))
            entries.append(entry)
            current.append(entry)
    if len(current) != 3 or {e["display_compatibility"] for e in current} != set(MODELS):
        raise PublicationError("Entrées Nextion du manifeste incomplètes")
    release = destination / "nextion/releases" / VERSION
    release.mkdir(parents=True)
    binary = destination / "binary"
    binary.mkdir()
    from datetime import datetime, timezone
    for model, folder in models.items():
        master = _asset_name(model, "HMI")
        stem = Path(master).stem
        shutil.copy2(folder / master, release / master)
        shutil.copytree(folder / "extracted", release / stem)
        shutil.copytree(folder / "previews", release / f"{stem}.previews")
        for evidence in ("fabrication.json", "ota-review.json"):
            shutil.copy2(folder / evidence, release / f"{stem}.{evidence}")
        receipt = json.loads((folder / "fabrication.json").read_text(encoding="utf-8"))
        if receipt.get("contract_registry_sha256"):
            registry = folder / "component-contracts.json"
            if not registry.is_file() or _sha(registry) != receipt["contract_registry_sha256"]:
                raise PublicationError("Registre des contrats modifié après fabrication")
            data = json.loads(registry.read_text(encoding="utf-8"))
            if (data.get("schema"), data.get("model"), data.get("page")) != (1, model, receipt["page"]):
                raise PublicationError("Registre des contrats hors périmètre")
            target = destination / "nextion/component-contracts" / model / (receipt["page"] + ".json")
            target.parent.mkdir(parents=True, exist_ok=True)
            shutil.copy2(registry, target)
    for entry in current:
        file, record = tfts[entry["display_compatibility"]]
        if entry["path"] != file.name or entry["kind"] != "nextion-tft" or entry["target"] != "nextion":
            raise PublicationError("Entrée manifeste non canonique")
        shutil.copy2(file, release / file.name)
        shutil.copy2(file, binary / file.name)
        entry.update(size=record["size"], sha256=record["sha256"],
                     build_date=datetime.now(timezone.utc).isoformat())
    payload = json.dumps(manifest, indent=2, ensure_ascii=False) + "\n"
    (binary / "manifest.json").write_text(payload, encoding="utf-8")
    (destination / "nextion/ota-published-manifest.json").write_text(payload, encoding="utf-8")
    print(f"[NEXTION] Phase 6 package: {destination}")
    return destination


def commit_release_package(worktree, package):
    """Commit the exact package in an isolated worktree; protect historical files."""
    import shutil
    worktree, package = Path(worktree), Path(package)
    files = sorted(p for p in package.rglob("*") if p.is_file())
    paths = []
    for directory in (package / "nextion/releases").iterdir():
        existing = worktree / "nextion/releases" / directory.name
        if existing.exists():
            # Never append or replace a different candidate under an existing release.
            for file in directory.rglob("*"):
                if file.is_file():
                    old = existing / file.relative_to(directory)
                    if not old.is_file() or _sha(old) != _sha(file):
                        raise PublicationError(f"Version historique protégée : {directory.name}")
    # Do not overwrite a registry changed by another publication since phase 3.
    for receipt_file in (package / "nextion/releases").glob("*/*.fabrication.json"):
        receipt = json.loads(receipt_file.read_text(encoding="utf-8"))
        if receipt.get("contract_registry_sha256"):
            target = worktree / "nextion/component-contracts" / receipt["model"] / (receipt["page"] + ".json")
            current = _sha(target) if target.is_file() else None
            if current not in (receipt.get("contract_registry_base_sha256"), receipt["contract_registry_sha256"]):
                raise PublicationError(f"Registre de contrats concurrent : {target}")
    for file in files:
        rel = file.relative_to(package)
        if rel.parts[0] == "binary":
            continue  # generated HTTP copies; canonical releases and snapshot are tracked
        dest = worktree / rel
        if rel.parts[:2] == ("nextion", "releases") and dest.exists() and _sha(dest) != _sha(file):
            raise PublicationError(f"Version historique protégée : {rel}")
        paths.append(rel.as_posix())
    for name in paths:
        dest = worktree / name
        dest.parent.mkdir(parents=True, exist_ok=True)
        shutil.copy2(package / name, dest)
    _git(worktree, "add", "-f", "--", *paths)
    _git(worktree, "commit", "--only", "-m", "build(nextion): publish approved HMI and TFT release", "--", *paths)
    return _git(worktree, "rev-parse", "HEAD")


def publish_release(root, stages, *, dry_run=False):
    """Use the current remote head, never local generated manifests or force push."""
    import tempfile
    root = Path(root)
    if dry_run:
        parent = root / ".pio"
        parent.mkdir(exist_ok=True)
        folder = Path(tempfile.mkdtemp(prefix="phase6-", dir=parent))
        return prepare_release(stages, root / "nextion/ota-published-manifest.json", folder / "package")
    if _is_ci():
        raise PublicationError("Publication interdite en CI")
    branch = _git(root, "symbolic-ref", "--quiet", "--short", "HEAD")
    urls = _git(root, "remote", "get-url", "--push", "--all", "origin").splitlines()
    if len(urls) != 1 or not _github_origin(urls[0]):
        raise PublicationError("Remote GitHub non autorisé")
    _git(root, "fetch", "origin", branch)
    head = _git(root, "rev-parse", "FETCH_HEAD")
    import shutil
    parent = root / ".pio"
    parent.mkdir(exist_ok=True)
    tmp = Path(tempfile.mkdtemp(prefix="nextion-release-", dir=parent))
    work = tmp / "worktree"
    _git(root, "worktree", "add", "--detach", str(work), head)
    try:
        package = prepare_release(stages, work / "nextion/ota-published-manifest.json",
                                  tmp / "package")
        commit = commit_release_package(work, package)
        _git(work, "push", "origin", f"HEAD:refs/heads/{branch}")
    except Exception:
        print(f"[NEXTION] Publication interrompue ; travail conservé : {work}", flush=True)
        raise
    _git(root, "worktree", "remove", str(work))
    shutil.rmtree(tmp)
    return commit
