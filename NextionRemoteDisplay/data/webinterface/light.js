const $ = (id) => document.getElementById(id);

// Optional embedded OTA view launched inside the Flow.io Updates page. All
// firmware bytes still POST directly to THIS ESP32 via same-origin HTTP.
// Progress reaches the parent browser via postMessage, not Wi-Fi/UDP polling.
const flowioOtaMode = new URLSearchParams(window.location.search).get("flowio_ota_embed");
const flowioOtaEmbedded = flowioOtaMode === "1" || flowioOtaMode === "nextion";
const flowioRelayArgs = new URLSearchParams(window.location.hash.slice(1));
const flowioRelayChannel = flowioOtaEmbedded ? String(flowioRelayArgs.get("channel") || "") : "";
const flowioRelayOrigin = flowioOtaEmbedded ? String(flowioRelayArgs.get("parent_origin") || "") : "";
let remoteBootId = null;
let pairedFlowioIp = '';
let remoteAutoUploadStarted = false;

// Only the Flow.io address authenticated by the Remote Display UDP link may
// trigger firmware upload via the cross-IP iframe bridge.
function trustedFlowioParent() {
  if (!pairedFlowioIp || !/^\d{1,3}(?:\.\d{1,3}){3}$/.test(pairedFlowioIp)) return false;
  try {
    const origin = new URL(flowioRelayOrigin);
    return origin.protocol === 'http:' && origin.hostname === pairedFlowioIp &&
      !origin.username && !origin.password && !origin.port &&
      origin.origin === flowioRelayOrigin;
  } catch (_) {
    return false;
  }
}

function relayRemoteOta(phase, sent, total, error) {
  if (!flowioOtaEmbedded || window.parent === window ||
      !/^[a-f0-9]{32}$/.test(flowioRelayChannel)) return;
  let origin;
  try {
    origin = new URL(flowioRelayOrigin);
  } catch (err) {
    return;
  }
  if (!["http:", "https:"].includes(origin.protocol) || origin.origin !== flowioRelayOrigin) return;
  window.parent.postMessage({
    protocol: "flowio-remote-ota-v1",
    channel: flowioRelayChannel,
    mode: flowioOtaMode === "nextion" ? "nextion" : "firmware",
    phase,
    // Older Remote Display portals do not advertise this capability.
    // Flow.io can then use its one-time, no-CORS legacy migration route.
    auto_upload_v1: flowioOtaMode === "1",
    auto_pull_v1: flowioOtaMode === "1",
    auto_nextion_pull_v1: flowioOtaMode === "nextion",
    sent: Number(sent) || 0,
    total: Number(total) || 0,
    error: typeof error === "string" ? error.slice(0, 120) : ""
  }, origin.origin);
}

function remoteOtaSleep(ms) {
  return new Promise((resolve) => setTimeout(resolve, ms));
}

// Do not probe OTA status while firmware is being received/written. Once the
// remote has accepted the firmware, do one tiny metadata read every 5 seconds.
// Only a NEW boot_id positively confirms a reboot; delay and congestion do
// not cause synthetic percentages or false "success".
async function waitForRemoteOtaReboot(previousBootId, statusNode, button) {
  relayRemoteOta("reconnect");
  for (let attempt = 0; attempt < 30; attempt++) {
    await remoteOtaSleep(attempt === 0 ? 3500 : 5000);
    const controller = new AbortController();
    const timeout = setTimeout(() => controller.abort(), 3500);
    try {
      const response = await fetch("/api/web/meta", { cache: "no-store", signal: controller.signal });
      if (!response.ok) continue;
      const meta = await response.json();
      const bootId = Number(meta.boot_id);
      if (previousBootId !== null && Number.isSafeInteger(bootId) && bootId > 0
          && bootId !== previousBootId) {
        remoteBootId = bootId;
        statusNode.textContent = "Redémarrage du Remote Display confirmé.";
        relayRemoteOta("complete");
        button.disabled = false;
        return;
      }
    } catch (err) {
      // Expected while the remote ESP32 is restarting. No false failure.
    } finally {
      clearTimeout(timeout);
    }
  }
  statusNode.textContent = "Firmware accepté ; nouveau démarrage non confirmé. Vérifiez le Remote Display.";
  relayRemoteOta("unverified");
  button.disabled = false;
}

if (flowioOtaEmbedded) {
  document.body.classList.add("flowio-ota-embed");
  if (flowioOtaMode === "nextion") document.body.classList.add("flowio-ota-nextion");
}

const ui = {
  product: "flow.io",
  rebootAfterWifi: false,
  isDisplay: false
};

const webSerial = {
  cursor: 0,
  session: "",
  paused: false,
  history: "",
  timer: 0,
  started: false
};

const moduleLogLevels = {
  modules: [],
  loading: false
};

function status(text) {
  // Keep the action button mounted when status messages change.
  $("statusMessage").textContent = text;
}

async function json(url, options) {
  const res = await fetch(url, options);
  const data = await res.json().catch(() => null);
  if (!res.ok || !data || data.ok === false) throw new Error(url);
  return data;
}

function form(values) {
  return new URLSearchParams(values);
}

function applyBrand(meta) {
  const profile = String((meta && (meta.profile || meta.profile_name)) || "").toLowerCase();
  const product = String((meta && meta.product_name) || "");
  const isDisplay = product === "Remote Display" || product === "RemoteDisplay" || product === "Flow Connect Display" || profile.indexOf("flowconnectdisplay") >= 0 || profile.indexOf("flow_connect_display") >= 0;
  const name = isDisplay ? "Remote Display" : profile === "micronova" ? "Pellet" : "Flow";
  const suffix = document.querySelector(".brand-io");
  $("brandName").textContent = name;
  if (suffix) suffix.textContent = isDisplay ? "" : ".io";
  $("brand").setAttribute("aria-label", isDisplay ? name : name + ".io");
  document.title = isDisplay ? name : name + ".io";
}

function applyCapabilities(meta) {
  ui.product = String((meta && meta.product_name) || ui.product);
  ui.rebootAfterWifi = !!(meta && meta.reboot_after_wifi_save);
  const reportedBootId = Number(meta && meta.boot_id);
  remoteBootId = Number.isSafeInteger(reportedBootId) && reportedBootId > 0
    ? reportedBootId : null;
  pairedFlowioIp = String((meta && meta.paired_flowio_ip) || '').trim();
  const profile = String((meta && (meta.profile || meta.profile_name)) || "").toLowerCase();
  ui.isDisplay = ui.product === "Remote Display" || ui.product === "RemoteDisplay" || ui.product === "Flow Connect Display" ||
    profile.indexOf("flowconnectdisplay") >= 0 ||
    profile.indexOf("flow_connect_display") >= 0;
  // Only the Remote Display profile shows the Flow.io wave before its
  // "Remote Display" title; other profiles keep their current header.
  $("brandLogo").classList.toggle("hidden", !ui.isDisplay);
  $("rebootBtn").classList.toggle("hidden", !ui.isDisplay || flowioOtaEmbedded);
  $("nextionRebootBtn").classList.toggle("hidden", !ui.isDisplay || flowioOtaEmbedded);
  $("firmwareBox").classList.toggle("hidden", !ui.isDisplay);
  $("nextionFirmwareBox").classList.toggle("hidden", !ui.isDisplay);
  $("webSerialBox").classList.toggle("hidden", !ui.isDisplay);
  $("udpTokenBox").classList.toggle("hidden", !ui.isDisplay);
  if (ui.isDisplay && !webSerial.started && !flowioOtaEmbedded) {
    webSerial.started = true;
    pollWebSerial();
  }
}

function setWebSerialStatus(message) {
  $("webSerialStatus").textContent = message;
}

function appendWebSerialText(text) {
  if (!text) return;
  webSerial.history = (webSerial.history + text).slice(-65536);
  const output = $("webSerialOutput");
  output.textContent = webSerial.history;
  if ($("webSerialFollow").checked) output.scrollTop = output.scrollHeight;
}

async function pollWebSerial() {
  if (!webSerial.paused && !document.hidden) {
    const controller = new AbortController();
    const timeout = setTimeout(() => controller.abort(), 4000);
    try {
      const query = new URLSearchParams({
        cursor: String(webSerial.cursor),
        session: webSerial.session
      });
      const response = await fetch("/api/logs?" + query.toString(), {
        cache: "no-store",
        signal: controller.signal
      });
      if (!response.ok) throw new Error("HTTP " + response.status);
      const text = await response.text();
      const nextSession = response.headers.get("X-Log-Session") || "";
      if (webSerial.session && webSerial.session !== nextSession) {
        appendWebSerialText("\n— ESP redémarré —\n");
      }
      webSerial.session = nextSession;
      webSerial.cursor = Number(response.headers.get("X-Log-Cursor")) || 0;
      const lost = Number(response.headers.get("X-Log-Lost")) || 0;
      if (lost) appendWebSerialText("— " + lost + " anciennes lignes non conservées —\n");
      appendWebSerialText(text);
      setWebSerialStatus("Connecté · actualisation chaque seconde");
    } catch (err) {
      setWebSerialStatus("Connexion interrompue · nouvelle tentative automatique");
    } finally {
      clearTimeout(timeout);
    }
  }
  webSerial.timer = setTimeout(pollWebSerial, 1000);
}

function initializeWebSerial() {
  refreshModuleLogLevels();
  $("webSerialPause").addEventListener("click", () => {
    webSerial.paused = !webSerial.paused;
    $("webSerialPause").textContent = webSerial.paused ? "Reprendre" : "Pause";
    setWebSerialStatus(webSerial.paused ? "En pause" : "Reprise…");
  });
  $("webSerialClear").addEventListener("click", () => {
    webSerial.history = "";
    $("webSerialOutput").textContent = "";
  });
  $("webSerialSave").addEventListener("click", () => {
    const url = URL.createObjectURL(new Blob([webSerial.history], { type: "text/plain;charset=utf-8" }));
    const link = document.createElement("a");
    link.href = url;
    link.download = "flowio-logs.txt";
    link.click();
    setTimeout(() => URL.revokeObjectURL(url), 1000);
  });
}

function renderModuleLogLevels() {
  const container = $("moduleLogLevels");
  container.textContent = "";
  for (const module of moduleLogLevels.modules) {
    const row = document.createElement("div");
    row.className = "module-log-row";

    const description = document.createElement("div");
    const name = document.createElement("div");
    name.className = "module-log-name";
    name.textContent = module.name;
    const current = document.createElement("div");
    current.className = "module-log-state";
    const levelNames = { debug: "Debug", info: "Info", warn: "Warning", error: "Error" };
    current.textContent = "Actif : " + (levelNames[module.level] || "Info");
    description.append(name, current);

    const actions = document.createElement("div");
    actions.className = "module-log-actions";
    for (const level of ["debug", "info"]) {
      const button = document.createElement("button");
      button.type = "button";
      button.className = "secondary" + (module.level === level ? " selected" : "");
      button.textContent = level === "debug" ? "Debug" : "Info";
      button.disabled = moduleLogLevels.loading;
      button.addEventListener("click", () => setModuleLogLevel(module.id, level));
      actions.appendChild(button);
    }
    row.append(description, actions);
    container.appendChild(row);
  }
}

async function refreshModuleLogLevels() {
  try {
    const data = await json("/api/log-levels", { cache: "no-store" });
    moduleLogLevels.modules = Array.isArray(data.modules) ? data.modules : [];
    renderModuleLogLevels();
  } catch (err) {
    $("moduleLogLevels").textContent = "Réglage des niveaux de logs indisponible.";
  }
}

async function setModuleLogLevel(moduleId, level) {
  moduleLogLevels.loading = true;
  renderModuleLogLevels();
  try {
    await json("/api/log-levels", {
      method: "POST",
      headers: { "Content-Type": "application/x-www-form-urlencoded" },
      body: form({ module: String(moduleId), level })
    });
    await refreshModuleLogLevels();
  } catch (err) {
    setWebSerialStatus("Impossible de modifier le niveau de log.");
  } finally {
    moduleLogLevels.loading = false;
    renderModuleLogLevels();
  }
}

let scanTimer = 0;

function scanStatus(text) {
  $("wifiScanStatus").textContent = text;
}

function renderWifiScan(data) {
  const nets = data && Array.isArray(data.networks) ? data.networks : [];
  const list = $("wifiSsidList");
  const current = ($("wifiSsid").value || "").trim();
  list.innerHTML = "";
  const manual = document.createElement("option");
  manual.value = "";
  manual.textContent = "Saisie manuelle";
  list.appendChild(manual);
  for (const net of nets) {
    if (!net || !net.ssid || net.hidden) continue;
    const opt = document.createElement("option");
    const secure = net.secure ? " (securise)" : " (ouvert)";
    const rssi = Number.isFinite(net.rssi) ? " " + net.rssi + " dBm" : "";
    opt.value = net.ssid;
    opt.textContent = (net.ssid + secure + rssi).slice(0, 72);
    list.appendChild(opt);
  }
  if (current) {
    for (const opt of list.options) {
      if (opt.value === current) {
        list.value = current;
        break;
      }
    }
  }
}

function updateScanStatus(data) {
  if (!data || data.ok !== true) {
    scanStatus("Scan réseau indisponible.");
    return;
  }
  const running = !!data.running || !!data.requested;
  const count = Number.isFinite(data.count) ? data.count : 0;
  const total = Number.isFinite(data.total_found) ? data.total_found : count;
  if (running) {
    scanStatus("Scan réseau en cours...");
    return;
  }
  scanStatus(count > 0
    ? "Scan réseau terminé : " + count + " réseaux affichés (" + total + " détectés)."
    : "Aucun réseau visible détecté.");
}

async function refreshWifiScan(trigger) {
  clearTimeout(scanTimer);
  try {
    if (trigger) {
      await json("/api/wifi/scan", {
        method: "POST",
        headers: { "Content-Type": "application/x-www-form-urlencoded" },
        body: form({ force: "1" })
      });
      scanStatus("Scan réseau lancé...");
    }

    let data = null;
    let lastErr = null;
    for (let attempt = 0; attempt < 8; attempt += 1) {
      try {
        data = await json("/api/wifi/scan", { cache: "no-store" });
        renderWifiScan(data);
        updateScanStatus(data);
        if (!data.running && !data.requested) break;
      } catch (err) {
        lastErr = err;
      }
      await new Promise((resolve) => setTimeout(resolve, 450));
    }

    if (!data && lastErr) {
      throw lastErr;
    }
    if (data && (data.running || data.requested)) {
      scanTimer = setTimeout(() => refreshWifiScan(false), 1200);
    }
  } catch (err) {
    scanStatus("Erreur scan réseau: " + err.message);
  }
}

// Reboot only the Nextion screen via UART; do not touch the ESP32.
async function rebootNextion() {
  const button = $("nextionRebootBtn");
  if (!ui.isDisplay || flowioOtaEmbedded || button.disabled) return;
  if (!window.confirm("Redémarrer uniquement le Nextion ? L'affichage sera brièvement interrompu.")) return;
  button.disabled = true;
  status("Envoi du redémarrage au Nextion…");
  try {
    const response = await json("/api/system/nextion/restart", {
      method: "POST",
      headers: { "X-Flowio-Nextion-Restart": "1" }
    });
    if (response.nextion_restart_sent !== true) throw new Error("nextion_restart_not_sent");
    // This acknowledges UART transmission, not a physical reboot confirmation.
    status("Commande de redémarrage envoyée au Nextion. ESP32 inchangé.");
  } catch (err) {
    status("Redémarrage Nextion indisponible (UART occupé ou OTA en cours).");
  } finally {
    button.disabled = false;
  }
}

// Reboot only the Remote Display ESP32. The existing HTTP route acknowledges
// the request first and schedules the restart 800 ms later.
async function rebootRemoteDisplay() {
  const button = $("rebootBtn");
  if (!ui.isDisplay || flowioOtaEmbedded || button.disabled) return;
  if (!window.confirm("Redémarrer le Remote Display ?")) return;

  const previousBootId = remoteBootId;
  button.disabled = true;
  status("Demande de redémarrage du Remote Display…");
  try {
    const response = await json("/api/system/reboot", { method: "POST" });
    if (response.reboot_scheduled !== true) throw new Error("reboot_not_scheduled");
  } catch (err) {
    status("Redémarrage refusé ou indisponible. Réessayez.");
    button.disabled = false;
    return;
  }

  status("Redémarrage en cours…");
  for (let attempt = 0; attempt < 20; attempt++) {
    await remoteOtaSleep(attempt === 0 ? 3000 : 4000);
    const controller = new AbortController();
    const timeout = setTimeout(() => controller.abort(), 3000);
    try {
      const response = await fetch("/api/web/meta", {
        cache: "no-store", signal: controller.signal
      });
      if (!response.ok) continue;
      const meta = await response.json();
      const bootId = Number(meta && meta.boot_id);
      // A HTTP 200 without a changed boot_id is not proof of a restart.
      if (previousBootId !== null && Number.isSafeInteger(bootId) && bootId > 0 &&
          bootId !== previousBootId) {
        applyBrand(meta);
        applyCapabilities(meta);
        $("subtitle").textContent =
          "Configuration Initiale - " + (meta.firmware_version || "flow.io");
        status("Remote Display redémarré.");
        button.disabled = false;
        return;
      }
    } catch (_) {
      // The ESP32 temporarily disconnects during its actual reboot.
    } finally {
      clearTimeout(timeout);
    }
  }
  status("Redémarrage non confirmé. Vérifiez le Remote Display.");
  button.disabled = false;
}

async function loadAll() {
  let metadataLoaded = false;
  try {
    const meta = await json("/api/web/meta");
    applyBrand(meta);
    applyCapabilities(meta);
    $("subtitle").textContent = "Configuration Initiale - " + (meta.firmware_version || "flow.io");
    metadataLoaded = true;
  } catch (err) {
    status("Meta indisponible");
  }

  if (flowioOtaEmbedded) {
    status(flowioOtaMode === "nextion"
      ? "Mise à jour du Nextion relié au Remote Display"
      : "Mise à jour du firmware distant");
    if ((flowioOtaMode === "1" || flowioOtaMode === "nextion") &&
        !trustedFlowioParent()) {
      // The old implementation sent an empty error, making Flow.io show
      // "mise à jour refusée" at 0% without explaining whether metadata or
      // the authenticated UDP parent origin failed. Never grant access
      // without a matched paired IP; only improve the diagnostics.
      const reason = metadataLoaded
        ? "flowio_parent_origin_not_paired"
        : "remote_metadata_unavailable";
      status("Canal OTA refusé : " + reason);
      relayRemoteOta("error", 0, 0, reason);
      return;
    }
    relayRemoteOta("ready");
    return; // No Wi-Fi credentials fetch, scan, or WebSerial in OTA embed mode.
  }

  try {
    const wifi = await json("/api/wifi/config");
    $("wifiEnabled").checked = !!wifi.enabled;
    $("wifiSsid").value = wifi.ssid || "";
    $("wifiPass").value = wifi.pass || "";
    status(""); // The reboot button replaces the unhelpful permanent "Prêt".
  } catch (err) {
    status("Erreur réseau: " + err.message);
  }
  if (ui.isDisplay) await loadUdpTokenStatus();
}

async function loadUdpTokenStatus() {
  try {
    const data = await json("/api/fcd/udp/token", { cache: "no-store" });
    $("udpTokenStatus").textContent = data.configured
      ? "Token configuré. Le contenu enregistré n’est jamais renvoyé par le Remote Display."
      : "Aucun token configuré. L’appairage est ouvert si Flow.io n’exige pas de token.";
  } catch (err) {
    $("udpTokenStatus").textContent = "État du token indisponible.";
  }
}

async function saveUdpToken(clear = false) {
  const token = $("udpToken").value;
  if (!clear && (!token || token.length > 32 || !/^[\x20-\x7e]{1,32}$/.test(token))) {
    $("udpTokenStatus").textContent =
      "Saisissez un token de 1 à 32 caractères ASCII imprimables.";
    return;
  }
  if (clear && !window.confirm("Effacer le token UDP du Remote Display et redémarrer ?")) return;
  const save = $("udpTokenSave");
  const reset = $("udpTokenClear");
  save.disabled = true;
  reset.disabled = true;
  try {
    const data = await json("/api/fcd/udp/token", {
      method: "POST",
      headers: {
        "Content-Type": "application/x-www-form-urlencoded",
        "X-Flowio-Token-Update": "1"
      },
      body: form(clear ? { clear: "1" } : { token })
    });
    $("udpToken").value = "";
    $("udpToken").type = "password";
    $("udpTokenShow").checked = false;
    $("udpTokenStatus").textContent = data.reboot_scheduled
      ? (clear ? "Token effacé." : "Token enregistré.") +
        " Redémarrage du Remote Display pour appliquer l’appairage UDP…"
      : "Token mis à jour.";
  } catch (err) {
    $("udpTokenStatus").textContent =
      "Échec de l’enregistrement du token. Vérifiez le format puis réessayez.";
    save.disabled = false;
    reset.disabled = false;
  }
}

async function saveWifi() {
  try {
    const data = await json("/api/wifi/config", {
      method: "POST",
      headers: { "Content-Type": "application/x-www-form-urlencoded" },
      body: form({
        enabled: $("wifiEnabled").checked ? "1" : "0",
        ssid: $("wifiSsid").value,
        pass: $("wifiPass").value
      })
    });
    status((ui.rebootAfterWifi || data.reboot_scheduled)
      ? "Réseau enregistre. Redemarrage en cours..."
      : "Réseau enregistre. Redemarrage immediat...");
    await fetch("/api/system/reboot", { method: "POST" });
  } catch (err) {
    status("Erreur réseau: " + err.message);
  }
}

function uploadFirmwareFile(options) {
  const file = options.file || $(options.fileId).files[0];
  const statusNode = $(options.statusId);
  if (!file) {
    statusNode.textContent = "Sélectionnez un fichier " + options.extension + ".";
    return;
  }
  if (!file.name.toLowerCase().endsWith(options.extension)) {
    statusNode.textContent = "Le fichier doit avoir l’extension " + options.extension + ".";
    return;
  }
  if (options.extension === ".tft" &&
      !/^FlowIO_Nextion_NX[A-Za-z0-9_-]+-[0-9]+\.[0-9]+\.[0-9]+\.tft$/.test(file.name)) {
    statusNode.textContent = "Nom de TFT non standard. Utilisez FlowIO_Nextion_<MODELE>-<VERSION>.tft.";
    return;
  }
  if (!options.skipConfirm && !window.confirm(options.confirmText)) return;

  const button = $(options.buttonId);
  const progress = $(options.progressId);
  const request = new XMLHttpRequest();
  const reportToFlowio = flowioOtaEmbedded &&
    (flowioOtaMode === "nextion" ? options.extension === ".tft" : options.extension === ".bin");
  const bootIdBeforeUpdate = remoteBootId;
  let lastReportedPercent = -1;
  button.disabled = true;
  progress.value = 0;
  statusNode.textContent = "Envoi du firmware...";
  request.open("POST", options.endpoint);
  request.setRequestHeader("Content-Type", "application/octet-stream");
  if (options.extension === ".tft") request.setRequestHeader("X-Flowio-TFT-Name", file.name);
  request.timeout = 650000; // match the firmware receiver’s congestion-tolerant limit
  request.upload.onprogress = (event) => {
    if (!event.lengthComputable) return;
    progress.value = Math.floor((event.loaded / event.total) * 100);
    statusNode.textContent = "Octets envoyés : " + event.loaded + " / " + event.total
      + " (" + progress.value + "%)";
    // Browser-local telemetry only, capped to at most 101 updates per upload.
    if (reportToFlowio && progress.value > lastReportedPercent) {
      lastReportedPercent = progress.value;
      relayRemoteOta("upload", event.loaded, event.total);
    }
  };
  request.onload = () => {
    let result = null;
    try { result = JSON.parse(request.responseText); } catch (err) { /* handled below */ }
    if (request.status === 202 && result && result.ok) {
      progress.value = 100;
      statusNode.textContent = options.successText;
      if (reportToFlowio) {
        relayRemoteOta("accepted");
        if (options.extension === ".tft") {
          // HTTP 202 comes only AFTER the Remote Display's UART write succeeds.
          // It does not reboot the remote ESP32. Do not poll its boot_id.
          relayRemoteOta("complete");
          button.disabled = false;
        } else {
          // The remote ESP32 already completed Update.end(false).
          void waitForRemoteOtaReboot(bootIdBeforeUpdate, statusNode, button);
        }
      }
      return;
    }
    statusNode.textContent = result && result.error
      ? "Mise à jour refusée : " + result.error
      : (options.failureText || "Mise à jour refusée ou invalide (HTTP " + request.status + ").");
    button.disabled = false;
    if (reportToFlowio) relayRemoteOta("error");
  };
  request.onerror = () => {
    statusNode.textContent = "Connexion interrompue. Vérifiez l’état de l’équipement avant de réessayer.";
    button.disabled = false;
    if (reportToFlowio) relayRemoteOta("error");
  };
  request.ontimeout = () => {
    statusNode.textContent = "Délai d’envoi dépassé. Vérifiez l’état de l’équipement avant de réessayer.";
    button.disabled = false;
    if (reportToFlowio) relayRemoteOta("error");
  };
  request.send(file);
}

// Embedded Flow.io control: the ESP32 itself requests the firmware from the
// existing update host. No cross-origin browser download and no full firmware
// buffer in either ESP32's RAM. One HTTP response streams genuine Flash progress.
function validManifestArtifactPath(path, filename) {
  const segments = String(path).split("/");
  return segments.shift() === "" && segments.pop() === filename &&
    segments.every(segment => /^[A-Za-z0-9_.-]+$/.test(segment) &&
      segment !== "." && segment !== "..");
}

async function pullManifestFirmware(data) {
  const button = $("firmwareUpload");
  const progress = $("firmwareProgress");
  const statusNode = $("firmwareStatus");
  const bootId = remoteBootId;
  button.disabled = true;
  progress.value = 0;
  try {
    const source = new URL(String(data.url || ""));
    if (source.protocol !== "http:" || source.username || source.password ||
        source.search || source.hash ||
        !/^\d{1,3}(?:\.\d{1,3}){3}$/.test(source.hostname) ||
        !validManifestArtifactPath(source.pathname, data.filename) ||
        !/^FlowIO_RemoteDisplay_ESP32-\d+\.\d+\.\d+\.bin$/.test(String(data.filename || "")) ||
        !Number.isSafeInteger(data.size) || data.size < 4096 || data.size > 0x180000 ||
        !/^[0-9a-f]{64}$/.test(String(data.sha256 || ""))) {
      throw new Error("Métadonnées du firmware distant invalides");
    }
    statusNode.textContent = "Le Remote Display télécharge et écrit le firmware en flux…";
    const response = await fetch("/api/system/firmware/pull", {
      method: "POST",
      cache: "no-store",
      headers: { "Content-Type": "application/json" },
      body: JSON.stringify({
        url: source.href, filename: data.filename, size: data.size, sha256: data.sha256
      })
    });
    if (!response.ok) {
      const problem = await response.json().catch(() => null);
      throw new Error(problem && problem.error || "HTTP " + response.status);
    }
    if (!response.body || !response.body.getReader) {
      throw new Error("Navigateur incompatible avec la progression HTTP en flux");
    }
    const reader = response.body.getReader();
    const decoder = new TextDecoder();
    let pending = "";
    let accepted = false;
    const consume = (line) => {
      if (!line.trim()) return;
      const item = JSON.parse(line);
      if (item.phase === "error") throw new Error(String(item.error || "Erreur OTA"));
      if (item.phase === "upload") {
        const sent = Number(item.sent), total = Number(item.total);
        if (!Number.isSafeInteger(sent) || total !== data.size || sent < 0 ||
            sent > total) throw new Error("Progression OTA incorrecte");
        progress.value = Math.max(progress.value, Math.floor(100 * sent / total));
        statusNode.textContent = "Lecture et écriture Flash : " + sent + " / " + total +
          " octets (" + progress.value + "%)";
        relayRemoteOta("upload", sent, total);
      }
      if (item.phase === "accepted") {
        if (Number(item.sent) !== data.size || Number(item.total) !== data.size) {
          throw new Error("Taille finale OTA incorrecte");
        }
        accepted = true;
      }
    };
    for (;;) {
      const chunk = await reader.read();
      if (chunk.done) break;
      pending += decoder.decode(chunk.value, { stream: true });
      if (pending.length > 4096) throw new Error("Réponse OTA trop volumineuse");
      let newline;
      while ((newline = pending.indexOf("\n")) >= 0) {
        const line = pending.slice(0, newline);
        pending = pending.slice(newline + 1);
        consume(line);
      }
    }
    pending += decoder.decode();
    if (pending.trim()) consume(pending);
    if (!accepted) throw new Error("Le Remote Display n'a pas confirmé la validation du firmware");
    progress.value = 100;
    statusNode.textContent = "Firmware SHA-256 validé ; redémarrage du Remote Display…";
    relayRemoteOta("accepted");
    void waitForRemoteOtaReboot(bootId, statusNode, button);
  } catch (error) {
    statusNode.textContent = "Mise à jour interrompue : " + String(error && error.message || error);
    button.disabled = false;
    relayRemoteOta("error", 0, 0, String(error && error.message || error));
  }
}

// Manifest-selected Nextion update. The Remote Display performs a first
// streaming SHA-256 pass BEFORE programming the physical UART display. A
// second GET feeds the existing whmi-wri/4096-byte ACK protocol. There is no
// browser-local file, CORS requirement, or poll during the transfer.
async function pullManifestNextionFirmware(data) {
  const button = $("nextionFirmwareUpload");
  const progress = $("nextionFirmwareProgress");
  const statusNode = $("nextionFirmwareStatus");
  button.disabled = true;
  progress.value = 0;
  try {
    const source = new URL(String(data.url || ""));
    if (source.protocol !== "http:" || source.username || source.password ||
        source.search || source.hash ||
        !/^\d{1,3}(?:\.\d{1,3}){3}$/.test(source.hostname) ||
        !validManifestArtifactPath(source.pathname, data.filename) ||
        !/^FlowIO_Nextion_NX[A-Za-z0-9_-]+-\d+\.\d+\.\d+\.tft$/.test(String(data.filename || "")) ||
        !Number.isSafeInteger(data.size) || data.size < 256 ||
        data.size > 8 * 1024 * 1024 ||
        !/^[0-9a-f]{64}$/.test(String(data.sha256 || ""))) {
      throw new Error("Métadonnées du TFT distant invalides");
    }
    const model = String(data.compatibility || "").trim();
    if (!model || !data.filename.startsWith("FlowIO_Nextion_" + model + "-")) {
      throw new Error("Modèle Nextion et TFT du manifeste incompatibles");
    }
    statusNode.textContent = "Téléchargement et pré-vérification SHA-256 du TFT…";
    const response = await fetch("/api/system/nextion-firmware/pull", {
      method: "POST",
      cache: "no-store",
      headers: { "Content-Type": "application/json" },
      body: JSON.stringify({
        url: source.href, filename: data.filename, size: data.size,
        sha256: data.sha256
      })
    });
    if (!response.ok) {
      const problem = await response.json().catch(() => null);
      throw new Error(problem && problem.error || "HTTP " + response.status);
    }
    if (!response.body || !response.body.getReader) {
      throw new Error("Navigateur incompatible avec la progression TFT en flux");
    }
    const reader = response.body.getReader();
    const decoder = new TextDecoder();
    let pending = "";
    let accepted = false;
    const consume = (line) => {
      if (!line.trim()) return;
      const item = JSON.parse(line);
      if (item.phase === "error") throw new Error(String(item.error || "Erreur transfert TFT"));
      if (item.phase === "verify" || item.phase === "upload") {
        const sent = Number(item.sent), total = Number(item.total);
        if (!Number.isSafeInteger(sent) || total !== data.size || sent < 0 ||
            sent > total) throw new Error("Progression TFT incorrecte");
        const percent = item.phase === "verify"
          ? Math.floor(30 * sent / total)
          : 30 + Math.floor(65 * sent / total);
        progress.value = Math.max(progress.value, percent);
        statusNode.textContent = item.phase === "verify"
          ? "Vérification du TFT : " + sent + " / " + total + " octets"
          : "UART Nextion acquitté : " + sent + " / " + total + " octets";
        relayRemoteOta(item.phase, sent, total);
      } else if (item.phase === "verified") {
        progress.value = Math.max(progress.value, 30);
        statusNode.textContent = "SHA-256 vérifié ; programmation UART Nextion…";
        relayRemoteOta("verified", data.size, data.size);
      } else if (item.phase === "accepted") {
        if (Number(item.sent) !== data.size || Number(item.total) !== data.size) {
          throw new Error("Acquittement final du TFT incorrect");
        }
        accepted = true;
      }
    };
    for (;;) {
      const chunk = await reader.read();
      if (chunk.done) break;
      pending += decoder.decode(chunk.value, { stream: true });
      if (pending.length > 4096) throw new Error("Réponse TFT trop volumineuse");
      let newline;
      while ((newline = pending.indexOf("\n")) >= 0) {
        const line = pending.slice(0, newline);
        pending = pending.slice(newline + 1);
        consume(line);
      }
    }
    pending += decoder.decode();
    if (pending.trim()) consume(pending);
    if (!accepted) throw new Error("Nextion n'a pas confirmé la programmation UART");
    progress.value = 100;
    statusNode.textContent = "TFT écrit et acquitté par le Nextion ; vérifiez son redémarrage.";
    // The Nextion, not the Remote Display ESP32, reboots; no boot_id poll.
    relayRemoteOta("accepted");
    relayRemoteOta("complete");
    button.disabled = false;
  } catch (error) {
    statusNode.textContent = "Mise à jour TFT interrompue : " +
      String(error && error.message || error);
    button.disabled = false;
    relayRemoteOta("error", 0, 0, String(error && error.message || error));
  }
}

// Only a paired Flow.io iframe may issue the manifest-selected OTA command.
window.addEventListener("message", (event) => {
  if (!flowioOtaEmbedded || remoteAutoUploadStarted ||
      !trustedFlowioParent() || event.source !== window.parent ||
      event.origin !== flowioRelayOrigin) return;
  const data = event.data;
  if (!data || data.protocol !== "flowio-remote-ota-v1" ||
      data.channel !== flowioRelayChannel) return;
  if (flowioOtaMode === "1" &&
      data.mode === "firmware" && data.command === "pull-url") {
    remoteAutoUploadStarted = true;
    void pullManifestFirmware(data);
  } else if (flowioOtaMode === "nextion" &&
      data.mode === "nextion" && data.command === "pull-tft") {
    remoteAutoUploadStarted = true;
    void pullManifestNextionFirmware(data);
  }
});

function uploadEspFirmware() {
  uploadFirmwareFile({
    fileId: "firmwareFile",
    buttonId: "firmwareUpload",
    progressId: "firmwareProgress",
    statusId: "firmwareStatus",
    extension: ".bin",
    endpoint: "/api/system/firmware",
    confirmText: "L’ESP va redémarrer après la mise à jour. Continuer ?",
    successText: "Firmware reçu et vérifié. Redémarrage de l’ESP..."
  });
}

function uploadNextionFirmware() {
  uploadFirmwareFile({
    fileId: "nextionFirmwareFile",
    buttonId: "nextionFirmwareUpload",
    progressId: "nextionFirmwareProgress",
    statusId: "nextionFirmwareStatus",
    extension: ".tft",
    endpoint: "/api/system/nextion-firmware",
    confirmText: "L’écran Nextion va redémarrer après la mise à jour. Continuer ?",
    successText: "Firmware reçu et acquitté. Redémarrage du Nextion...",
    failureText: "Le transfert a échoué. Le Nextion peut nécessiter un redémarrage ou un nouveau chargement."
  });
}

$("rebootBtn").addEventListener("click", () => rebootRemoteDisplay());
$("nextionRebootBtn").addEventListener("click", () => rebootNextion());
$("wifiScanBtn").addEventListener("click", () => refreshWifiScan(true));
$("wifiSsidList").addEventListener("change", () => {
  const value = $("wifiSsidList").value;
  if (value) $("wifiSsid").value = value;
});
$("wifiSave").addEventListener("click", () => saveWifi());
$("udpTokenShow").addEventListener("change", () => {
  $("udpToken").type = $("udpTokenShow").checked ? "text" : "password";
});
$("udpTokenSave").addEventListener("click", () => saveUdpToken(false));
$("udpTokenClear").addEventListener("click", () => saveUdpToken(true));
$("firmwareUpload").addEventListener("click", () => uploadEspFirmware());
$("nextionFirmwareUpload").addEventListener("click", () => uploadNextionFirmware());
initializeWebSerial();
loadAll();
