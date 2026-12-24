(function () {
  var versionKey = 'flow_web_asset_version';
  var themeKey = 'flow_web_theme';
  var scriptLoads = new Map();
  var cssLoads = new Map();

  function sleep(ms) {
    return new Promise(function (resolve) { setTimeout(resolve, ms); });
  }

  function parseRetryAfterMs(value, fallbackMs) {
    var raw = String(value || '').trim();
    if (!raw) return fallbackMs;
    var sec = Number(raw);
    if (Number.isFinite(sec) && sec >= 0) {
      return Math.max(120, Math.min(10000, Math.round(sec * 1000)));
    }
    var ts = Date.parse(raw);
    if (Number.isFinite(ts)) {
      return Math.max(120, Math.min(10000, ts - Date.now()));
    }
    return fallbackMs;
  }

  function setBootStatus(text, isError) {
    var bootStatus = document.getElementById('bootStatus');
    if (!bootStatus) return;
    bootStatus.textContent = text;
    bootStatus.className = isError ? 'boot-status error' : 'boot-status';
  }

  function getStoredVersion() {
    try {
      return String(localStorage.getItem(versionKey) || '').trim();
    } catch (err) {
      return '';
    }
  }

  function storeVersion(version) {
    if (!version) return;
    try {
      localStorage.setItem(versionKey, version);
    } catch (err) {}
  }

  function readStoredTheme() {
    try {
      return localStorage.getItem(themeKey) === 'dark' ? 'dark' : 'light';
    } catch (err) {
      return 'light';
    }
  }

  function applyStoredTheme() {
    var theme = readStoredTheme();
    try {
      document.documentElement.setAttribute('data-theme', theme);
      document.documentElement.style.colorScheme = theme;
    } catch (err) {}
    return theme;
  }

  function assetUrl(path, version) {
    if (!version) return path;
    return path + '?v=' + encodeURIComponent(version);
  }

  async function busyFetch(url, options, policy) {
    var cfg = policy || {};
    var retries = Number.isFinite(cfg.retries) ? cfg.retries : 4;
    var backoff = Array.isArray(cfg.backoffMs) && cfg.backoffMs.length
      ? cfg.backoffMs.slice()
      : [300, 700, 1500, 2600];

    var lastError = null;
    for (var attempt = 0; attempt <= retries; attempt += 1) {
      try {
        var response = await fetch(url, options || {});
        if (response.status !== 503 || options?.signal?.aborted) return response;
        if (attempt >= retries) return response;
        var retryAfterHeader = response.headers ? response.headers.get('Retry-After') : '';
        var fallback = backoff[Math.min(attempt, backoff.length - 1)] || 1200;
        var waitMs = parseRetryAfterMs(retryAfterHeader, fallback);
        setBootStatus('flow.io occupé, nouvelle tentative...');
        await sleep(waitMs);
      } catch (err) {
        lastError = err;
        if (options?.signal?.aborted || attempt >= retries) throw err;
        var networkWait = backoff[Math.min(attempt, backoff.length - 1)] || 1200;
        await sleep(networkWait);
      }
    }
    if (lastError) throw lastError;
    throw new Error('fetch_failed');
  }

  function loadScriptOnce(src, policy) {
    if (scriptLoads.has(src)) return scriptLoads.get(src);
    var promise = (async function () {
      var retries = policy && Number.isFinite(policy.retries) ? policy.retries : 3;
      var timeoutMs = policy && Number.isFinite(policy.timeoutMs) ? policy.timeoutMs : 9000;
      var backoff = policy && Array.isArray(policy.backoffMs) ? policy.backoffMs : [350, 900, 1800];
      for (var attempt = 0; attempt <= retries; attempt += 1) {
        try {
          await new Promise(function (resolve, reject) {
            var script = document.createElement('script');
            var settled = false;
            var timer = setTimeout(function () {
              if (settled) return;
              settled = true;
              reject(new Error('script_timeout'));
            }, timeoutMs);
            script.src = src;
            script.async = false;
            script.onload = function () {
              if (settled) return;
              settled = true;
              clearTimeout(timer);
              resolve();
            };
            script.onerror = function () {
              if (settled) return;
              settled = true;
              clearTimeout(timer);
              reject(new Error('script_error'));
            };
            document.body.appendChild(script);
          });
          return true;
        } catch (err) {
          if (attempt >= retries) throw err;
          await sleep(backoff[Math.min(attempt, backoff.length - 1)] || 1200);
        }
      }
      return false;
    })();

    scriptLoads.set(src, promise);
    promise.catch(function () {
      scriptLoads.delete(src);
    });
    return promise;
  }

  function loadCssOnce(href, policy) {
    if (cssLoads.has(href)) return cssLoads.get(href);
    var promise = (async function () {
      var retries = policy && Number.isFinite(policy.retries) ? policy.retries : 3;
      var timeoutMs = policy && Number.isFinite(policy.timeoutMs) ? policy.timeoutMs : 8000;
      var backoff = policy && Array.isArray(policy.backoffMs) ? policy.backoffMs : [250, 700, 1400];
      for (var attempt = 0; attempt <= retries; attempt += 1) {
        try {
          await new Promise(function (resolve, reject) {
            var link = document.createElement('link');
            var settled = false;
            var timer = setTimeout(function () {
              if (settled) return;
              settled = true;
              reject(new Error('css_timeout'));
            }, timeoutMs);
            link.rel = 'stylesheet';
            link.href = href;
            link.onload = function () {
              if (settled) return;
              settled = true;
              clearTimeout(timer);
              resolve();
            };
            link.onerror = function () {
              if (settled) return;
              settled = true;
              clearTimeout(timer);
              reject(new Error('css_error'));
            };
            document.head.appendChild(link);
          });
          return true;
        } catch (err) {
          if (attempt >= retries) throw err;
          await sleep(backoff[Math.min(attempt, backoff.length - 1)] || 1200);
        }
      }
      return false;
    })();

    cssLoads.set(href, promise);
    promise.catch(function () {
      cssLoads.delete(href);
    });
    return promise;
  }

  // Icon font served by flow.io itself: the interface needs no Internet access.
  // display 'block' hides an icon name until its glyph can be drawn. A broken
  // download is retried once; if flow.io still cannot send it, the same icons
  // are taken from Google Fonts when Internet is reachable.
  var iconFontFamily = 'Material Symbols Rounded';
  var iconFontRemoteHref = 'https://fonts.googleapis.com/icon?family=Material+Symbols+Rounded&display=block';

  function addIconFontFace(version) {
    var font = new FontFace(iconFontFamily,
      'url(' + assetUrl('/webinterface/msr.woff2', version) + ') format("woff2")',
      { display: 'block', weight: '500 600' });
    document.fonts.add(font);
    return font;
  }

  function useRemoteIconFont() {
    var link = document.createElement('link');
    link.rel = 'stylesheet';
    link.href = iconFontRemoteHref;
    document.head.appendChild(link);
  }

  function registerIconFont(version) {
    if (typeof FontFace !== 'function' || !document.fonts) {
      useRemoteIconFont();
      return;
    }
    try {
      var first = addIconFontFace(version);
      first.loaded.catch(function () {
        document.fonts.delete(first);
        return sleep(1500).then(function () {
          var retry = addIconFontFace(version);
          return retry.load().catch(function () {
            document.fonts.delete(retry);
            useRemoteIconFont();
          });
        });
      });
    } catch (err) {
      useRemoteIconFont();
    }
  }

  async function fetchShellMarkup(url, versioned) {
    // A versioned shell URL never changes content: the browser may keep it.
    var res = await busyFetch(url, { cache: versioned ? 'default' : 'no-store' }, { retries: 4 });
    if (!res.ok) throw new Error('shell');
    return res.text();
  }

  async function fetchWebMetaVersion() {
    var res = await busyFetch('/api/web/meta', { cache: 'no-store' }, { retries: 4 });
    if (!res.ok) throw new Error('meta');
    var data = await res.json();
    if (!data || data.ok !== true) throw new Error('meta');
    window.__FLOW_WEB_META__ = data;
    window.__FLOW_WEB_META_AT__ = Date.now();
    var version = '';
    if (typeof data.web_asset_version === 'string') {
      version = data.web_asset_version.trim();
    }
    return version;
  }

  async function bootstrap() {
    var root = document.getElementById('app-root');
    if (!root) return;
    applyStoredTheme();

    try {
      var version = '';
      try {
        version = await fetchWebMetaVersion();
      } catch (err) {
        version = getStoredVersion();
      }

      window.__FLOW_WEB_ASSET_VERSION__ = version;
      storeVersion(version);
      // One file at a time: the ESP32 drops transfers when several large
      // responses stream together (ERR_CONTENT_LENGTH_MISMATCH in the browser).
      await loadCssOnce(assetUrl('/webinterface/app-core.css', version), { retries: 3 });
      // Registered before the shell: the font downloads once an icon is drawn,
      // and display 'block' keeps icon names hidden until then.
      registerIconFont(version);
      var shellMarkup = await fetchShellMarkup(assetUrl('/webinterface/sh.html', version), !!version);
      root.innerHTML = shellMarkup;
      root.className = '';
      await loadScriptOnce(assetUrl('/webinterface/app.js', version), { retries: 3 });
    } catch (err) {
      setBootStatus("Chargement de l'interface impossible.", true);
    }
  }

  window.FlowWebCore = {
    sleep: sleep,
    assetUrl: assetUrl,
    parseRetryAfterMs: parseRetryAfterMs,
    busyFetch: busyFetch,
    loadScriptOnce: loadScriptOnce,
    loadCssOnce: loadCssOnce,
    bootstrap: bootstrap,
    applyStoredTheme: applyStoredTheme,
    setBootStatus: setBootStatus
  };
})();
