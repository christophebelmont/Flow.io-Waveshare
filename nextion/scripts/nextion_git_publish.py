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
        result.extend((f"{release}/{name}", f"binary/{name}"))
    result.append("binary/manifest.json")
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
    """Ignore non-Nextion manifest updates, including pending local commits.

    The OTA manifest is shared by ESP32, SPIFFS and Nextion. A local ESP32
    build may change its hash without touching either HMI or any TFT.
    """
    nextion_paths = [p for p in paths if p != "binary/manifest.json"]
    if _git(root, "status", "--porcelain", "--untracked-files=all",
            "--", *nextion_paths):
        return True

    committed = _git_manifest_entries(root, "HEAD", version)
    try:
        current_raw = (root / "binary/manifest.json").read_text(
            encoding="utf-8")
    except (OSError, UnicodeDecodeError):
        current_raw = ""
    if _manifest_nextion_entries(current_raw, version) != committed:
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
    # Compare only commits reachable from the local HEAD but not the remote.
    # A diff origin/dev..HEAD can wrongly detect changes that exist ONLY on
    # a newer remote and cause a pointless (non-fast-forward) push attempt.
    base = subprocess.run(
        ["git", "-C", str(root), "merge-base", remote_sha, head_sha],
        text=True, capture_output=True, check=False)
    if base.returncode or not base.stdout.strip():
        print("[NEXTION GitHub] Historique distant sans ancêtre commun : "
              "publication automatique ignorée.", flush=True)
        return False
    common = base.stdout.strip()
    if common == head_sha:
        return False
    if _git(root, "diff", "--name-only", common,
            head_sha, "--", *nextion_paths):
        return True
    return committed != _git_manifest_entries(root, common, version)


def publish(root: Path, version: str = "7.0.0") -> str | None:
    """Commit only HMI-derived files, then push safely to origin/current branch."""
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

    # The OTA manifest is shared by ESP32, SPIFFS and Nextion. Do not stage
    # manifest changes that contain only unrelated firmware dates/hashes,
    # even when an HMI/nxwright source edit genuinely needs publishing.
    try:
        local_manifest = (root / "binary/manifest.json").read_text(
            encoding="utf-8")
    except (OSError, UnicodeDecodeError):
        local_manifest = ""
    previous_manifest = subprocess.run(
        ["git", "-C", str(root), "show", "HEAD:binary/manifest.json"],
        text=True, capture_output=True, check=False)
    previous_raw = previous_manifest.stdout if previous_manifest.returncode == 0 else ""
    if (_manifest_nextion_entries(local_manifest, version)
            == _manifest_nextion_entries(previous_raw, version)):
        paths = [path for path in paths if path != "binary/manifest.json"]
    elif (previous_raw and _manifest_other_entries(local_manifest, version)
          != _manifest_other_entries(previous_raw, version)):
        # A Git commit always records the complete manifest file. Do not mix
        # an unpublished ESP32/SPIFFS binary hash into a Nextion-only commit.
        print("[NEXTION GitHub] Publication locale uniquement : le manifeste "
              "contient des modifications Nextion ET ESP32/SPIFFS. Aucun "
              "commit automatique mélangé ; synchroniser les autres firmwares "
              "ou préparer une publication manuelle cohérente.", flush=True)
        return None

    # RemoteDisplay integration ignores binary/ by design because it contains
    # large ESP32 firmware artifacts. Force-add ONLY the three checked Nextion
    # TFT paths and binary/manifest.json; never force-add an entire directory.
    binary_paths = [item for item in paths if item.startswith("binary/")]
    source_paths = [item for item in paths if not item.startswith("binary/")]
    _git(root, "add", "-A", "--", *source_paths)
    _git(root, "add", "-f", "-A", "--", *binary_paths)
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
