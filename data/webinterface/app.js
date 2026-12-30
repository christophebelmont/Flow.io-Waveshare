    const drawer = document.getElementById('drawer');
    const overlay = document.getElementById('overlay');
    const menuToggles = Array.from(document.querySelectorAll('[data-menu-toggle]'));
    const menuItems = Array.from(document.querySelectorAll('.menu-item'));
    const pages = Array.from(document.querySelectorAll('.page'));
    const mobileTopbarTitle = document.getElementById('mobileTopbarTitle');
    const desktopPageTitle = document.getElementById('desktopPageTitle');
    const headerNetworkIcon = document.getElementById('headerNetworkIcon');
    const networkConfigIcon = document.getElementById('networkConfigIcon');
    const applyNetworkIcon = document.getElementById('applyNetworkIcon');
    const headerWifiDot = document.getElementById('headerWifiDot');
    const headerWifiStatus = document.getElementById('headerWifiStatus');
    const headerReachabilityDot = document.getElementById('headerReachabilityDot');
    const headerDeviceStatus = document.getElementById('headerDeviceStatus');
    const headerClockLabel = document.getElementById('headerClockLabel');
    const headerClockStatus = document.getElementById('headerClockStatus');
    const appHeader = document.querySelector('.app-header');
    const appHeaderStatus = document.querySelector('.app-header-status');
    const mobileTopbar = document.querySelector('.mobile-topbar');
    const mobileHeaderQuery = window.matchMedia('(max-width: 900px)');
    const themeToggle = document.getElementById('themeToggle');

    // On mobile the network and device badges move into the sticky top bar
    // (reduced to icon + status dot) and nothing is added to the drawer.
    function syncMobileStatusLayout(isMobile) {
      if (!appHeaderStatus || !appHeader) return;
      const target = isMobile ? mobileTopbar : appHeader;
      if (target && appHeaderStatus.parentElement !== target) target.appendChild(appHeaderStatus);
    }

    function watchMobileStatusLayout() {
      syncMobileStatusLayout(mobileHeaderQuery.matches);
      const onChange = (event) => syncMobileStatusLayout(event.matches);
      if (typeof mobileHeaderQuery.addEventListener === 'function') {
        mobileHeaderQuery.addEventListener('change', onChange);
      } else if (typeof mobileHeaderQuery.addListener === 'function') {
        mobileHeaderQuery.addListener(onChange);
      }
    }

    watchMobileStatusLayout();

    const flowWebAssetVersionStorageKey = 'flow_web_asset_version';
    const flowWebThemeStorageKey = 'flow_web_theme';
    const deferredVisualAssetsStateKey = 'flow_web_deferred_visual_assets';
    const upgradeUiSessionStorageKey = 'flow_upgrade_ui_session';
    const upgradeSuccessReloadStorageKey = 'flow_upgrade_success_reloaded';
    let upgradeSuccessReloadCountdownTimer = null;
    const upgradeStatusPollActiveMs = 900;
    const upgradeStatusPollReconnectMs = 5000;
    const upgradeStatusPollDoneMs = 7000;
    const upgradeStatusPollIdleMs = 15000;
    const upgradeStatusPollErrorMs = 10000;
    const rebootActionDelaySeconds = 5;
    const deferredMenuAssetStartDelayMs = 520;
    const deferredMenuAssetStepMs = 140;
    const deferredMenuAssetReloadDelayMs = 1400;
    const deferredMenuAssetReloadStepMs = 850;
    const deferredMenuAssetReloadFallbackDelayMs = 6500;
    const deviceReachabilityProbeMs = 5000;
    const deviceReachabilityFetchTimeoutMs = 2500;
    const deviceReachabilityLostThreshold = 3;
    const remoteMenuIconFontLinkId = 'flowMenuIconFontRemote';
    const remoteMenuIconFontHref = 'https://fonts.googleapis.com/icon?family=Material+Symbols+Rounded&display=block';
    const remoteMenuIconLigatures = {
      'icon-dashboard': 'dashboard',
      'icon-io': 'cable',
      'icon-data': 'hub',
      'icon-derived': 'functions',
      'icon-calibration': 'science',
      'icon-terminal': 'list_alt',
      'icon-history': 'history',
      'icon-activity': 'list_alt',
      'icon-system': 'system_update_alt',
      'icon-flowcfg': 'settings',
      'icon-remote-display': 'cast',
      'icon-info': 'info',
      'icon-users': 'group'
    };
    const infoRefreshActiveMs = 10000;
    const infoLocalRefreshMs = 1000;
    const infoFlowRefreshActiveMs = 10000;
    const infoFlowRefreshIdleMs = 10000;
    const cfgI18nDebugEnabled = false;
    const flowStatusDebugEnabled = true;
    let webAssetVersion = '';
    let loadedWebAssetVersion = '';
    let localFirmwareVersion = '-';
    let nextionDisplayVersion = '';
    let nextionDisplayPresent = false;
    let nextionDisplayDetected = false;
    let nextionDisplayRemote = false;
    let nextionBootTransport = '';
    let remoteNextionConnected = false;
    let remoteNextionEnabled = false;
    let remoteNextionIp = '';
    let remoteDisplayPageUrl = '';
    let remoteNextionFirmwareVersion = '';
    let remoteNextionProtocol = '';
    let nextionDisplayModel = '';
    let nextionDisplayCompatibility = '';
    let localUptimeMs = 0;
    let localHeap = {};
    let webProfileName = 'flow.io';
    let webDeviceName = 'flowio';
    let infoLastMac = '-';
    let webProfileKey = 'flowio';
    let webRuntimeEventsAvailable = false;
    let hideMenuSvg = false;
    let disableWebIcons = false;
    let unifyStatusCardIcons = false;
    let flowStatusLiveTimer = null;
    let pageLoadToken = 0;
    let currentPageId = '';
    let deferredVisualAssetsScheduled = false;
    let menuAssetsActivated = false;
    let deferredMenuAssetsArmed = false;
    let fieldApplyCheckIcon = '✓';
    let networkMode = 'none';
    let networkTransport = 'none';
    let currentFlowTimeSourceLabel = '';
    let useRemoteMenuIcons = false;
    let remoteMenuIconFontReady = false;
    let remoteMenuIconFontPromise = null;
    let appHeaderClockTimer = null;
    let deviceReachabilityTimer = null;
    let deviceReachabilityInFlight = false;
    let deviceReachabilityMisses = 0;
    let deviceReachabilityReachable = false;
    const pendingSystemActionCountdowns = new Map();
    let activeAnchoredPopover = null;
    let webUiLocale = 'fr';
    let webUiLocaleProbeInFlight = false;
    let webUiLocaleProbePromise = null;
    let webUiLocaleNextProbeAt = 0;
    const webUiLocaleProbeActiveMs = 5000;
    const webUiLocaleProbeIdleMs = 15000;
    let webUiI18n = { fr: {}, en: {} };
    const webUiLocaleBundleState = {
      loaded: {},
      loading: {}
    };

    function normalizeWebUiLocale(raw) {
      const value = String(raw || '').trim().toLowerCase().replace('_', '-');
      if (!value) return 'fr';
      if (value.startsWith('en')) return 'en';
      return 'fr';
    }

    function currentWebLocaleTag() {
      return webUiLocale === 'en' ? 'en-US' : 'fr-FR';
    }

    function tr(key, fallback) {
      const localized = webUiI18n[webUiLocale] && webUiI18n[webUiLocale][key];
      if (typeof localized === 'string' && localized.length > 0) return localized;
      const fr = webUiI18n.fr && webUiI18n.fr[key];
      if (typeof fr === 'string' && fr.length > 0) return fr;
      if (typeof fallback === 'string' && fallback.length > 0) return fallback;
      return key;
    }

    function cfgI18nDebugLog(message, details) {
      if (!cfgI18nDebugEnabled) return;
      if (!window || !window.console || typeof window.console.info !== 'function') return;
      if (typeof details === 'undefined') {
        window.console.info('[cfg-i18n] ' + String(message || ''));
        return;
      }
      window.console.info('[cfg-i18n] ' + String(message || ''), details);
    }

    function flowStatusDebugLog(message, details) {
      if (!flowStatusDebugEnabled) return;
      if (!window || !window.console || typeof window.console.warn !== 'function') return;
      if (typeof details === 'undefined') {
        window.console.warn('[flow-status] ' + String(message || ''));
        return;
      }
      window.console.warn('[flow-status] ' + String(message || ''), details);
    }

    function cfgDocTr(token, fallback) {
      const key = String(token || '').trim();
      if (!key) return String(fallback || '');
      const localized = flowCfgDocI18nMap && flowCfgDocI18nMap[key];
      if (typeof localized === 'string' && localized.length > 0) return localized;
      if (typeof fallback === 'string' && fallback.length > 0) return fallback;
      return key;
    }

    function webI18nAssetUrlForLocale(locale) {
      const base = assetUrl('/webinterface/i18n/' + locale + '.json');
      const sep = base.indexOf('?') >= 0 ? '&' : '?';
      return base + sep + 'l=' + encodeURIComponent(locale);
    }

    async function ensureWebUiLocaleBundle(locale, forceReload) {
      const normalized = normalizeWebUiLocale(locale);
      if (!forceReload && webUiLocaleBundleState.loaded[normalized]) return true;
      if (webUiLocaleBundleState.loading[normalized]) {
        return webUiLocaleBundleState.loading[normalized];
      }

      const promise = (async () => {
        try {
          // A versioned URL never changes content: the browser may keep it.
          const response = await fetchWithBusyRetry(
            webI18nAssetUrlForLocale(normalized),
            { cache: (forceReload || !webAssetVersion) ? 'no-store' : 'default' }
          );
          const payload = await response.json().catch(() => null);
          const source = payload && typeof payload === 'object' && payload.translations && typeof payload.translations === 'object'
            ? payload.translations
            : payload;
          if (!response.ok || !source || typeof source !== 'object') return false;

          const mapped = {};
          Object.keys(source).forEach((rawKey) => {
            if (typeof source[rawKey] !== 'string') return;
            const key = String(rawKey || '').trim();
            if (!key) return;
            mapped[key] = source[rawKey];
          });
          webUiI18n[normalized] = mapped;
          webUiLocaleBundleState.loaded[normalized] = true;
          return true;
        } catch (err) {
          return false;
        } finally {
          delete webUiLocaleBundleState.loading[normalized];
        }
      })();

      webUiLocaleBundleState.loading[normalized] = promise;
      return promise;
    }

    function applyStaticTranslations() {
      document.querySelectorAll('[data-i18n]').forEach((node) => {
        const key = String(node.getAttribute('data-i18n') || '').trim();
        if (!key) return;
        const fallback = String(node.textContent || '').trim();
        node.textContent = tr(key, fallback);
      });
      document.querySelectorAll('[data-i18n-placeholder]').forEach((node) => {
        const key = String(node.getAttribute('data-i18n-placeholder') || '').trim();
        if (!key) return;
        const fallback = String(node.getAttribute('placeholder') || '').trim();
        node.setAttribute('placeholder', tr(key, fallback));
      });
      document.querySelectorAll('[data-i18n-title]').forEach((node) => {
        const key = String(node.getAttribute('data-i18n-title') || '').trim();
        if (!key) return;
        const fallback = String(node.getAttribute('title') || '').trim();
        node.setAttribute('title', tr(key, fallback));
      });
      document.querySelectorAll('[data-i18n-aria-label]').forEach((node) => {
        const key = String(node.getAttribute('data-i18n-aria-label') || '').trim();
        if (!key) return;
        const fallback = String(node.getAttribute('aria-label') || '').trim();
        node.setAttribute('aria-label', tr(key, fallback));
      });
      refreshPoolAiResultTitle();
    }

    function applyWebUiLocale(locale) {
      const normalized = normalizeWebUiLocale(locale);
      if (webUiLocale === normalized) {
        applyStaticTranslations();
        syncMobileTopbarTitle(getActivePageId());
        updateInfoLoadButtonsText();
        updateThemeToggleUi(currentThemePreference());

        ensureWebUiLocaleBundle(normalized, false).then((loaded) => {
          if (!loaded || webUiLocale !== normalized) return;
          applyStaticTranslations();
          syncMobileTopbarTitle(getActivePageId());
          updateInfoLoadButtonsText();
          updateThemeToggleUi(currentThemePreference());
          applyProfileUiText();
          syncMenuIconFallbacks();
          renderInfoPanel();
          renderInfoHealth();
          refreshPoolMeasuresView();
          renderDerivedValuesIfLoaded();
          if (getActivePageId() === 'page-dashboard' && poolConfigLoadedOnce) {
            loadPoolConfig(true).catch(() => {});
          }

        }).catch(() => {});
        return;
      }
      webUiLocale = normalized;
      document.documentElement.lang = webUiLocale;
      document.body.setAttribute('data-ui-locale', webUiLocale);
      applyStaticTranslations();
      syncMobileTopbarTitle(getActivePageId());
      updateInfoLoadButtonsText();
      updateThemeToggleUi(currentThemePreference());
      applyProfileUiText();
      syncMenuIconFallbacks();
      renderInfoPanel();
      renderInfoHealth();
      refreshPoolMeasuresView();
      renderDerivedValuesIfLoaded();
      refreshCfgDocLocaleRuntime(true).catch(() => {});

      ensureWebUiLocaleBundle(normalized, false).then((loaded) => {
        if (!loaded || webUiLocale !== normalized) return;
        applyStaticTranslations();
        syncMobileTopbarTitle(getActivePageId());
        updateInfoLoadButtonsText();
        updateThemeToggleUi(currentThemePreference());
        applyProfileUiText();
        syncMenuIconFallbacks();
        renderInfoPanel();
        renderInfoHealth();
        refreshPoolMeasuresView();
        if (getActivePageId() === 'page-dashboard' && poolConfigLoadedOnce) {
          loadPoolConfig(true).catch(() => {});
        }
        refreshCfgDocLocaleRuntime(true).catch(() => {});
      }).catch(() => {});
    }

    async function fetchConfiguredWebUiLocale() {
      const res = await fetchWithBusyRetry('/api/flowcfg/module?name=system', { cache: 'no-store' });
      const data = await res.json().catch(() => null);
      if (!res.ok || !data || data.ok !== true || !data.data || typeof data.data !== 'object') {
        cfgI18nDebugLog('flowcfg/system unavailable for locale probe', {
          ok: !!(data && data.ok),
          status: res ? res.status : 0
        });
        return null;
      }
      const payload = data.data;
      cfgI18nDebugLog('flowcfg/system locale payload', payload);
      const tryLocale = (value) => {
        const raw = String(value || '').trim();
        if (!raw) return '';
        return normalizeWebUiLocale(raw);
      };

      const direct = tryLocale(payload.lang);
      if (direct) {
        cfgI18nDebugLog('locale resolved from key `lang`', { locale: direct });
        return direct;
      }

      const keyedCandidates = ['system/lang', 'system.lang', 'web/lang', 'web.lang'];
      for (const key of keyedCandidates) {
        if (!Object.prototype.hasOwnProperty.call(payload, key)) continue;
        const candidate = tryLocale(payload[key]);
        if (candidate) {
          cfgI18nDebugLog('locale resolved from key `' + key + '`', { locale: candidate });
          return candidate;
        }
      }

      const nestedCandidates = ['system', 'web'];
      for (const groupKey of nestedCandidates) {
        const group = payload[groupKey];
        if (!group || typeof group !== 'object') continue;
        const candidate = tryLocale(group.lang);
        if (candidate) {
          cfgI18nDebugLog('locale resolved from nested `' + groupKey + '.lang`', { locale: candidate });
          return candidate;
        }
      }

      cfgI18nDebugLog('locale probe failed: no matching key found', Object.keys(payload));
      return null;
    }

    async function refreshWebUiLocale(forceRefresh) {
      const now = Date.now();
      const probeWindow = (!document.hidden && getActivePageId() === 'page-info')
        ? webUiLocaleProbeActiveMs
        : webUiLocaleProbeIdleMs;
      if (!forceRefresh && now < webUiLocaleNextProbeAt) return;
      if (webUiLocaleProbeInFlight) {
        if (webUiLocaleProbePromise) {
          await webUiLocaleProbePromise.catch(() => {});
        }
        return;
      }
      webUiLocaleProbeInFlight = true;
      webUiLocaleProbePromise = (async () => {
        try {
          const next = await fetchConfiguredWebUiLocale();
          if (next) applyWebUiLocale(next);
        } catch (err) {
        } finally {
          webUiLocaleProbeInFlight = false;
          webUiLocaleNextProbeAt = Date.now() + probeWindow;
          webUiLocaleProbePromise = null;
        }
      })();
      await webUiLocaleProbePromise;
    }

    function normalizeNetworkMode(value) {
      const raw = String(value || '').trim().toLowerCase();
      if (raw === 'ap' || raw === 'accesspoint' || raw === 'access_point') return 'ap';
      if (raw === 'station' || raw === 'sta') return 'station';
      if (raw === 'ethernet') return 'ethernet';
      return 'none';
    }

    function normalizeNetworkType(value) {
      const raw = String(value || '').trim().toLowerCase();
      if (raw === 'ethernet' || raw === 'eth' || raw === 'wired') return 'ethernet';
      if (raw === 'wifi' || raw === 'wi-fi' || raw === 'station' || raw === 'sta') return 'wifi';
      return '';
    }

    function normalizeNetworkTransport(value) {
      const raw = normalizeNetworkType(value);
      return raw || 'none';
    }

    function isAccessPointMode() {
      return normalizeNetworkMode(networkMode) === 'ap';
    }

    function applyMenuIconSourcePreference(useRemote) {
      useRemoteMenuIcons = !!useRemote;
      document.body.classList.toggle('menu-icons-remote', useRemoteMenuIcons);
      document.body.classList.toggle('menu-icons-letter-fallback', false);
      syncMenuIconFallbacks();
    }

    function menuIconLigatureForNode(iconNode) {
      if (!iconNode || !iconNode.classList) return '';
      const iconClasses = Object.keys(remoteMenuIconLigatures);
      for (let i = 0; i < iconClasses.length; i += 1) {
        const cls = iconClasses[i];
        if (iconNode.classList.contains(cls)) return remoteMenuIconLigatures[cls];
      }
      return '';
    }

    function ensureRemoteMenuIconFontLoaded() {
      if (remoteMenuIconFontReady) return Promise.resolve(true);
      if (remoteMenuIconFontPromise) return remoteMenuIconFontPromise;

      remoteMenuIconFontPromise = new Promise((resolve) => {
        let link = document.getElementById(remoteMenuIconFontLinkId);
        if (link) {
          remoteMenuIconFontReady = link.getAttribute('data-flow-ready') === '1';
          if (remoteMenuIconFontReady) {
            resolve(true);
            return;
          }
          link.remove();
        }
        link = document.createElement('link');
        link.id = remoteMenuIconFontLinkId;
        link.rel = 'stylesheet';
        link.href = remoteMenuIconFontHref;
        let done = false;
        const finalize = (ok) => {
          if (done) return;
          done = true;
          remoteMenuIconFontReady = !!ok;
          if (remoteMenuIconFontReady) {
            link.setAttribute('data-flow-ready', '1');
          }
          resolve(remoteMenuIconFontReady);
        };
        link.onload = () => finalize(true);
        link.onerror = () => finalize(false);
        document.head.appendChild(link);
        setTimeout(() => finalize(false), 2600);
      }).finally(() => {
        remoteMenuIconFontPromise = null;
      });

      return remoteMenuIconFontPromise;
    }

    function menuFallbackLetter(label) {
      const text = String(label || '').trim();
      if (!text) return '?';
      return Array.from(text)[0].toLocaleUpperCase(currentWebLocaleTag());
    }

    function iconCheckText() {
      return '✓';
    }

    function syncMenuIconFallbacks() {
      const useLetterFallback = document.body.classList.contains('menu-icons-letter-fallback');
      menuItems.forEach((item) => {
        if (!item) return;
        const icon = item.querySelector('.ico');
        const label = item.querySelector('.label');
        if (!icon || !label) return;
        const fallback = menuFallbackLetter(label.textContent);
        icon.setAttribute('data-fallback-text', fallback);
        if (disableWebIcons || useLetterFallback) {
          icon.textContent = fallback;
          return;
        }
        if (useRemoteMenuIcons) {
          icon.textContent = menuIconLigatureForNode(icon);
          return;
        }
        icon.textContent = '';
      });
    }

    function syncRenderedCheckFallbacks() {
      const checkText = iconCheckText();
      document.querySelectorAll('.status-flag-check.is-true').forEach((node) => {
        if (!node) return;
        node.textContent = checkText;
      });
      document.querySelectorAll('.control-field-apply').forEach((node) => {
        if (!node) return;
        node.textContent = checkText;
      });
    }

    function applyIconUsagePreference(disabled) {
      disableWebIcons = !!disabled;
      document.body.classList.toggle('web-icons-disabled', disableWebIcons);
      document.body.classList.toggle('menu-icons-letter-fallback', false);
      fieldApplyCheckIcon = iconCheckText();
      syncMenuIconFallbacks();
      syncRenderedCheckFallbacks();
    }

    function applyMenuIconPreference(hidden) {
      hideMenuSvg = !!hidden;
      document.body.classList.toggle('menu-icons-disabled', hideMenuSvg);
    }

    function applyStatusIconPreference(unified) {
      unifyStatusCardIcons = !!unified;
    }

    function resolveLocalFirmwareVersion() {
      return '-';
    }

    function ingestWebProfileMeta(data) {
      if (!data || typeof data !== 'object') return;
      const rawProfile = String(data.profile_name || data.profile || '').trim();
      if (rawProfile) {
        webProfileName = rawProfile;
        webProfileKey = rawProfile.toLowerCase();
      }
      const rawDeviceName = String(data.devicename || data.deviceName || '').trim();
      webDeviceName = rawDeviceName || 'flowio';
      webRuntimeEventsAvailable = data.runtime_events === true;
      if (getActivePageId() === 'page-dashboard' && !document.hidden) dashboardLiveUpdates.start();
      ensureRuntimeDomainState();
      runtimeManifestDomainCache = null;
      runtimeManifestDomainLoadPromise = null;
      applyLogSourceUi();
      applyProfileUiText();
      renderMeasureDomainTabs();
    }

    async function applyMenuIconModeFromMeta(data) {
      const mode = normalizeNetworkMode(data && data.network_mode);
      networkMode = mode;
      networkTransport = normalizeNetworkTransport(data && (data.network_transport || data.transport));
      applyMenuIconSourcePreference(false);
    }

    function isWaveshareProfile() {
      const key = String(webProfileKey || '').trim().toLowerCase();
      return key === 'waveshare'
        || key === 'flowios3'
        || key === 'esp32s3'
        || key === 'esp32-s3'
        || key === 'flowio-s3'
        || key.indexOf('waveshare') >= 0
        || key.indexOf('flowios3') >= 0;
    }

    function isFlowIOProfile() {
      return String(webProfileKey || '').trim().toLowerCase() === 'flowio';
    }

    function createRuntimeDomainState() {
      return { loading: true, entries: [], gaugeEntries: [], values: [], gaugeValues: [], sondeSlots: [], alarmSlots: [], error: '', requestSeq: 0 };
    }

    function ensureRuntimeDomainState() {
      runtimeMeasureDomainKeys.forEach((domainKey) => {
        if (!poolMeasureDomainState[domainKey]) {
          poolMeasureDomainState[domainKey] = createRuntimeDomainState();
        }
      });
    }

    function setLabelForInput(inputId, text) {
      const label = document.querySelector('label[for="' + inputId + '"]');
      if (label) label.textContent = text;
    }

    function hideFieldForInput(inputId, hidden) {
      const input = document.getElementById(inputId);
      const field = input ? input.closest('.field') : null;
      if (field) field.hidden = !!hidden;
    }

    function setSystemActionVisible(buttonId, visible) {
      const button = document.getElementById(buttonId);
      const action = button ? button.closest('.system-action') : null;
      if (action) action.hidden = !visible;
    }

    function setBrandWordmark(firstPart) {
      const first = String(firstPart || '').trim() || 'Flow';
      document.querySelectorAll('.brand-flow').forEach((node) => {
        node.textContent = first;
      });
      document.querySelectorAll('.brand-wordmark,.mobile-title,.drawer-user').forEach((node) => {
        node.setAttribute('aria-label', first + '.io');
      });
      document.title = first + '.io';
    }

    let factoryResetCapabilityBlocked = false;

    function syncFactoryResetAction() {
      if (!factoryResetDeviceActionBtn) return;
      factoryResetDeviceActionBtn.hidden = factoryResetCapabilityBlocked || !isAdminSession();
      factoryResetDeviceActionBtn.disabled = factoryResetCapabilityBlocked;
    }

    function applyProfileUiText() {
      if (!document.body) return;
      setBrandWordmark('Flow');
      if (rebootDeviceTargetSelect) {
        const labelsByTarget = {
          local: 'flow.io',
          nextion: 'Nextion',
          factory_reset: 'Init Usine'
        };
        Array.from(rebootDeviceTargetSelect.options || []).forEach((option) => {
          if (!option) return;
          if (Object.prototype.hasOwnProperty.call(labelsByTarget, option.value)) {
            option.text = labelsByTarget[option.value];
          }
        });
        factoryResetCapabilityBlocked = false;
        syncFactoryResetAction();
      }
    }

    try {
      const browserLocale = (navigator && navigator.language) ? String(navigator.language) : '';
      webUiLocale = normalizeWebUiLocale(browserLocale);
    } catch (err) {
    }

    try {
      loadedWebAssetVersion = String(window.__FLOW_WEB_ASSET_VERSION__ || '').trim();
    } catch (err) {
      loadedWebAssetVersion = '';
    }
    webAssetVersion = loadedWebAssetVersion;
    if (!webAssetVersion) {
      webAssetVersion = getStorageValue(localStorage, flowWebAssetVersionStorageKey);
    }

    localFirmwareVersion = resolveLocalFirmwareVersion();
    try {
      const initialMeta = window.__FLOW_WEB_META__;
      if (initialMeta && typeof initialMeta === 'object') {
        const rawProfile = String(initialMeta.profile_name || initialMeta.profile || '').trim();
        if (rawProfile) {
          webProfileName = rawProfile;
          webProfileKey = rawProfile.toLowerCase();
        }
        const rawDeviceName = String(initialMeta.devicename || initialMeta.deviceName || '').trim();
        webDeviceName = rawDeviceName || 'flowio';
        webRuntimeEventsAvailable = initialMeta.runtime_events === true;
        networkMode = normalizeNetworkMode(initialMeta.network_mode);
        networkTransport = normalizeNetworkTransport(initialMeta.network_transport || initialMeta.transport);
      }
    } catch (err) {
    }

    function assetUrl(path) {
      if (!webAssetVersion) return path;
      const sep = path.indexOf('?') >= 0 ? '&' : '?';
      return path + sep + 'v=' + encodeURIComponent(webAssetVersion);
    }

    async function fetchWithBusyRetry(url, options, fetchImpl) {
      let res;
      if (typeof fetchImpl === 'function') {
        res = await fetchImpl(url, options);
      } else if (window.FlowWebCore && typeof window.FlowWebCore.busyFetch === 'function') {
        res = await window.FlowWebCore.busyFetch(url, options, { retries: 4 });
      } else {
        res = await fetch(url, options);
      }
      if (res && res.status === 401) {
        redirectToLogin();
      }
      return res;
    }

    function getStorageValue(storage, key) {
      try {
        return String(storage.getItem(key) || '').trim();
      } catch (err) {
        return '';
      }
    }

    function setStorageValue(storage, key, value) {
      try {
        storage.setItem(key, value);
      } catch (err) {
      }
    }

    function normalizeThemePreference(raw) {
      return String(raw || '').trim().toLowerCase() === 'dark' ? 'dark' : 'light';
    }

    function currentThemePreference() {
      return normalizeThemePreference(getStorageValue(localStorage, flowWebThemeStorageKey));
    }

    function themeToggleLabel(theme) {
      const isDark = theme === 'dark';
      if (webUiLocale === 'en') return isDark ? 'Light mode' : 'Dark mode';
      return isDark ? 'Mode clair' : 'Mode sombre';
    }

    function themeToggleTitle(theme) {
      const isDark = theme === 'dark';
      if (webUiLocale === 'en') return isDark ? 'Switch to light mode' : 'Switch to dark mode';
      return isDark ? 'Activer le mode clair' : 'Activer le mode sombre';
    }

    function updateThemeToggleUi(theme) {
      if (!themeToggle) return;
      const currentTheme = normalizeThemePreference(theme);
      const label = themeToggleLabel(currentTheme);
      const title = themeToggleTitle(currentTheme);
      const wrapper = themeToggle.closest('.theme-switch');
      const labelNode = wrapper ? wrapper.querySelector('.theme-toggle-label') : null;
      themeToggle.checked = currentTheme === 'dark';
      themeToggle.setAttribute('aria-label', title);
      if (wrapper) wrapper.setAttribute('title', title);
      if (labelNode) labelNode.textContent = label;
    }

    function applyThemePreference(theme, persist) {
      const currentTheme = normalizeThemePreference(theme);
      document.documentElement.setAttribute('data-theme', currentTheme);
      document.documentElement.style.colorScheme = currentTheme;
      if (persist) {
        setStorageValue(localStorage, flowWebThemeStorageKey, currentTheme);
      }
      updateThemeToggleUi(currentTheme);
    }

    function createRequestLimiter(limit) {
      let active = 0;
      const pending = [];
      function startNext() {
        while (active < limit && pending.length) {
          const job = pending.shift();
          active += 1;
          Promise.resolve().then(job.run).then(job.resolve, job.reject).finally(() => {
            active -= 1;
            startNext();
          });
        }
      }
      return (run) => new Promise((resolve, reject) => {
        pending.push({ run, resolve, reject });
        startNext();
      });
    }

    const limitJsonRead = createRequestLimiter(2);

    async function fetchJsonResponse(url, options, fetchImpl) {
      const readResponse = async () => {
        const res = await fetchWithBusyRetry(url, options, fetchImpl);
        const data = await res.json().catch(() => null);
        return { res, data };
      };
      // Hold admission through body consumption, not merely receipt of headers.
      const method = String((options && options.method) || 'GET').toUpperCase();
      return method === 'GET' ? limitJsonRead(readResponse) : readResponse();
    }

    // The firmware sends a stable reason and its facts; the sentence is chosen here.
    function poolRefusalMessage(refusal) {
      if (!refusal || typeof refusal.reason !== 'string') return '';
      const key = 'refusal.' + refusal.reason;
      const sentence = tr(key, '');
      if (sentence === key) return '';
      const number = (value) => Number(value).toLocaleString(webUiLocale, { maximumFractionDigits: 2 });
      const cause = poolRefusalMessage(refusal.cause);
      return sentence
        .replace('{device}', () => String(refusal.device || ''))
        .replace('{value}', () => number(refusal.value))
        .replace('{limit}', () => number(refusal.limit)) + (cause && ' : ' + cause);
    }

    function extractApiErrorMessage(data, fallback) {
      if (!data || typeof data !== 'object') return fallback;
      const err = data.err;
      if (!err || typeof err !== 'object') return fallback;

      const msg = poolRefusalMessage(err) || (typeof err.msg === 'string' ? err.msg.trim() : '');
      const code = typeof err.code === 'string' ? err.code.trim() : '';
      const where = typeof err.where === 'string' ? err.where.trim() : '';
      const debugDetail = typeof err.detail === 'string' ? err.detail.trim() : '';
      const detail = msg || [code, where].filter(Boolean).join(' @ ');
      const composed = [detail, debugDetail].filter(Boolean).join(' | ');
      if (!composed) return fallback;
      return fallback ? (fallback + ' : ' + composed) : composed;
    }

    function normalizeUpgradeHttpErrorMessage(rawMessage, fallback) {
      const normalizedFallback = String(fallback || tr('updates.err.updateGeneric', 'Erreur de mise à jour.')).trim();
      let raw = String(rawMessage || '').trim().replace(/^error:\s*/i, '');
      if (normalizedFallback && raw.toLowerCase().startsWith(normalizedFallback.toLowerCase())) {
        raw = raw.slice(normalizedFallback.length).replace(/^\s*:\s*/, '').trim() || raw;
      }
      if (!raw) return normalizedFallback;
      const lower = raw.toLowerCase();
      const folded = typeof lower.normalize === 'function'
        ? lower.normalize('NFD').replace(/[\u0300-\u036f]/g, '')
        : lower;

      if (folded.includes('serveur http injoignable') || folded.includes('failed to fetch') || folded.includes('load failed')) {
        return tr('updates.err.serverUnreachable', 'Serveur HTTP d’upgrade non joignable.');
      }

      if (folded.includes('manifest introuvable (404)')) {
        return tr('updates.err.manifestNotFound', 'Manifest d’upgrade introuvable sur le serveur (404).');
      }

      if (folded.includes('fichier de mise a jour introuvable (404)')) {
        return tr('updates.err.fileNotFound', 'Fichier de mise à jour introuvable sur le serveur (404).');
      }

      const httpStatusMatch = folded.match(/(?:erreur\s+http|http)\s+(-?\d+)/);
      if (httpStatusMatch && httpStatusMatch[1]) {
        const status = httpStatusMatch[1];
        if (status === '404') return tr('updates.err.fileNotFound', 'Fichier de mise à jour introuvable sur le serveur (404).');
        if (status.charAt(0) === '-') return tr('updates.err.serverUnreachable', 'Serveur HTTP d’upgrade non joignable.');
        return tr('updates.err.httpStatus', 'Erreur HTTP {status} renvoyée par le serveur d’upgrade.')
          .replace('{status}', status);
      }

      return raw;
    }

    function ensureOkJsonResponse(response, message) {
      if (!response.res.ok || !response.data || response.data.ok !== true) {
        throw new Error(extractApiErrorMessage(response.data, message));
      }
      return response.data;
    }

    async function fetchOkJson(url, options, message, fetchImpl) {
      return ensureOkJsonResponse(await fetchJsonResponse(url, options, fetchImpl), message);
    }

    function createUrlEncodedBody(values) {
      const body = new URLSearchParams();
      Object.keys(values || {}).forEach((key) => {
        const value = values[key];
        body.set(key, value === null || typeof value === 'undefined' ? '' : String(value));
      });
      return body.toString();
    }

    function createFormPostOptions(values) {
      return {
        method: 'POST',
        headers: { 'Content-Type': 'application/x-www-form-urlencoded;charset=UTF-8' },
        body: createUrlEncodedBody(values)
      };
    }

    function utf8ByteLength(value) {
      const text = String(value || '');
      if (typeof TextEncoder === 'function') {
        return new TextEncoder().encode(text).length;
      }
      return text.length;
    }

    function runAsyncTaskSafely(task) {
      return Promise.resolve().then(task).catch(() => {});
    }

    function createIntervalRunner(task, delayMs) {
      let timer = null;
      return {
        start() {
          if (timer) return;
          timer = setInterval(() => {
            runAsyncTaskSafely(task);
          }, delayMs);
        },
        stop() {
          if (!timer) return;
          clearInterval(timer);
          timer = null;
        }
      };
    }

    function createTimeoutRunner(task) {
      let timer = null;
      return {
        schedule(delayMs) {
          this.stop();
          timer = setTimeout(() => {
            timer = null;
            runAsyncTaskSafely(task);
          }, delayMs);
        },
        stop() {
          if (!timer) return;
          clearTimeout(timer);
          timer = null;
        }
      };
    }

    function bindClickAction(el, handler) {
      if (!el) return;
      el.addEventListener('click', () => {
        runAsyncTaskSafely(handler);
      });
    }

    function getActivePageId() {
      if (currentPageId) return currentPageId;
      const active = document.querySelector('.page.active');
      return active ? active.id : '';
    }

    function buildNodeGrid(className, items) {
      const nodes = (items || []).filter((item) => item && typeof item.nodeType === 'number');
      if (nodes.length === 0) return null;
      const wrapper = document.createElement('div');
      wrapper.className = className;
      nodes.forEach((node) => wrapper.appendChild(node));
      return wrapper;
    }

    function currentDeferredVisualAssetsVersion() {
      return (webAssetVersion || loadedWebAssetVersion || 'noversion').trim() || 'noversion';
    }

    function getDeferredVisualAssetsWarmState() {
      return getStorageValue(localStorage, deferredVisualAssetsStateKey);
    }

    function hasWarmDeferredVisualAssets() {
      return getDeferredVisualAssetsWarmState() === currentDeferredVisualAssetsVersion();
    }

    function markDeferredVisualAssetsWarm() {
      setStorageValue(localStorage, deferredVisualAssetsStateKey, currentDeferredVisualAssetsVersion());
    }

    function navigationType() {
      try {
        const navEntries = performance.getEntriesByType('navigation');
        if (navEntries && navEntries[0] && typeof navEntries[0].type === 'string') {
          return navEntries[0].type;
        }
      } catch (err) {
      }
      try {
        if (performance && performance.navigation) {
          if (performance.navigation.type === 1) return 'reload';
          if (performance.navigation.type === 0) return 'navigate';
        }
      } catch (err) {
      }
      return '';
    }

    function isReloadNavigation() {
      return navigationType() === 'reload';
    }

    function activateMenuAssets() {
      if (menuAssetsActivated) return;
      menuAssetsActivated = true;
      markDeferredVisualAssetsWarm();
    }

    function armDeferredMenuAssets() {
      if (deferredMenuAssetsArmed || menuAssetsActivated) return;
      deferredMenuAssetsArmed = true;
      activateMenuAssets();
    }

    function scheduleDeferredVisualAssets() {
      if (deferredVisualAssetsScheduled) return;
      deferredVisualAssetsScheduled = true;
      armDeferredMenuAssets();
    }

    function shouldDeferWebAssetReloadForOta() {
      // The remote Nextion TFT update uses a separate monitor and does not
      // create a local upgradeUiSession. Reloading web assets mid-transfer
      // would destroy that monitor even though the device is still flashing.
      if (remoteOtaMonitor && !remoteOtaMonitor.finished) return true;
      const current = readUpgradeUiSession();
      if (!current || !upgradeUsesReconnect(current.target)) return false;
      const phase = String(current.phase || 'idle');
      // Avoid the generic asset-version reload racing with the explicit
      // three-second success countdown or interrupting OTA progress.
      return !!current.awaitingReconnect
        || upgradeSuccessReloadCountdownTimer !== null
        || phase === 'target' || phase === 'download' || phase === 'flash'
        || phase === 'reboot' || phase === 'reconnect';
    }

    // app-core.js has just read /api/web/meta to choose the asset version:
    // the start-up reuses that answer instead of asking the ESP32 again.
    const bootstrapWebMetaMaxAgeMs = 5000;
    let bootstrapWebMetaTaken = false;

    function freshBootstrapWebMeta() {
      const meta = window.__FLOW_WEB_META__;
      const fetchedAt = Number(window.__FLOW_WEB_META_AT__);
      if (!meta || meta.ok !== true || !Number.isFinite(fetchedAt)) return null;
      return Date.now() - fetchedAt <= bootstrapWebMetaMaxAgeMs ? meta : null;
    }

    function takeBootstrapWebMeta() {
      if (bootstrapWebMetaTaken) return null;
      bootstrapWebMetaTaken = true;
      return freshBootstrapWebMeta();
    }

    async function loadWebMeta(options) {
      try {
        const data = takeBootstrapWebMeta()
          || await fetchOkJson('/api/web/meta', { cache: 'no-store' }, 'meta web indisponible');
        ingestWebProfileMeta(data);

        if (typeof data.web_asset_version === 'string') {
          const announcedVersion = data.web_asset_version.trim();
          if (announcedVersion) {
            const previousVersion = (webAssetVersion || '').trim();
            webAssetVersion = announcedVersion;
            if (previousVersion && previousVersion !== announcedVersion) {
              runtimeManifestDomainCache = null;
              runtimeManifestDomainLoadPromise = null;
            }
            setStorageValue(localStorage, flowWebAssetVersionStorageKey, announcedVersion);
            if (loadedWebAssetVersion && loadedWebAssetVersion !== announcedVersion
                && !shouldDeferWebAssetReloadForOta()) {
              const reloadKey = 'flow_web_asset_reload_once';
              try {
                if (sessionStorage.getItem(reloadKey) !== announcedVersion) {
                  sessionStorage.setItem(reloadKey, announcedVersion);
                  window.location.reload();
                  return;
                }
              } catch (err) {
                window.location.reload();
                return;
              }
            }
            try {
              if (sessionStorage.getItem('flow_web_asset_reload_once') === announcedVersion) {
                sessionStorage.removeItem('flow_web_asset_reload_once');
              }
            } catch (err) {
            }
          }
        }
        applyIconUsagePreference(false);
        applyMenuIconPreference(false);
        applyStatusIconPreference(!!data.unify_status_card_icons);
        const visualPreferencesReady = Promise.resolve().then(() => applyMenuIconModeFromMeta(data)).then(() => refreshWebUiLocale(false));
        if (options && options.deferVisualPreferences) {
          visualPreferencesReady.catch(() => {});
        } else {
          await visualPreferencesReady;
        }
        if (!disableWebIcons && hasWarmDeferredVisualAssets()) {
          activateMenuAssets(false);
        }
        scheduleDeferredVisualAssets();
        if (typeof data.firmware_version === 'string') {
          const trimmed = data.firmware_version.trim();
          if (trimmed) {
            localFirmwareVersion = trimmed;
          }
        }
        const rawNextionVersion = String(data.nextion_display_version || '').trim();
        nextionDisplayVersion = rawNextionVersion && rawNextionVersion !== '0' ? rawNextionVersion : '';
        nextionDisplayPresent = data.nextion_display_detected === true;
        nextionDisplayRemote = data.nextion_display_remote === true;
        nextionBootTransport = String(data.nextion_transport || '');
        // A live UDP transport is not proof of a physical model.
        nextionDisplayDetected = nextionDisplayPresent;
        remoteNextionConnected = data.remote_nextion_connected === true;
        remoteNextionEnabled = data.remote_nextion_enabled === true;
        remoteNextionIp = remoteNextionEnabled && remoteNextionConnected
          ? String(data.remote_nextion_ip || '').trim() : '';
        remoteNextionFirmwareVersion = remoteNextionEnabled && remoteNextionConnected
          ? String(data.remote_nextion_firmware_version || '').trim() : '';
        remoteNextionProtocol = remoteNextionEnabled && remoteNextionConnected
          ? String(data.remote_nextion_protocol || '').trim() : '';
        syncRemoteDisplayPage(data);
        nextionDisplayModel = String(data.nextion_display_model || '').trim();
        nextionDisplayCompatibility = String(data.nextion_display_compatibility || '').trim();
        localUptimeMs = Number(data.upms) || 0;
        localHeap = (data.heap && typeof data.heap === 'object') ? data.heap : {};
        renderUpgradeCatalog();
        refreshAppHeader(getActivePageId());
        if (isPageActive('page-status')) {
          refreshFlowStatus(false).catch(() => {});
        }
      } catch (err) {
        scheduleDeferredVisualAssets();
      }
    }

    function isMobileLayout() {
      return window.innerWidth <= 900;
    }

    function resolvePageMenuLabel(pageId) {
      const item = document.querySelector('[data-page="' + pageId + '"]');
      if (!item) return '';
      const label = item.querySelector('.label');
      return String(label && label.textContent ? label.textContent : '').trim();
    }

    function formatHeaderNetworkStatus() {
      try {
        const wifiDomain = (flowStatusDomainCache.wifi && flowStatusDomainCache.wifi.data && flowStatusDomainCache.wifi.data.ok === true)
          ? flowStatusDomainCache.wifi.data
          : null;
        const wifi = (wifiDomain && wifiDomain.wifi && typeof wifiDomain.wifi === 'object') ? wifiDomain.wifi : null;
        if (wifi) {
          if (typeof wifi.rdy === 'boolean') {
            return wifi.rdy ? tr('info.state.connected', 'Connecté') : tr('info.state.disconnected', 'Déconnecté');
          }
          const type = formatInfoNetworkType(wifi.typ);
          if (type && type !== '-') return type;
        }
      } catch (err) {
      }
      const mode = normalizeNetworkMode(networkMode);
      if (mode === 'ap') return 'AP';
      const type = currentFlowNetworkType();
      if (type) return formatInfoNetworkType(type);
      if (mode === 'station') return tr('info.netType.wifi', 'Wifi');
      if (mode === 'ethernet') return tr('info.netType.ethernet', 'Ethernet');
      return '-';
    }

    function effectiveNetworkType(wifi, domainReady) {
      const transport = normalizeNetworkType(networkTransport);
      if (transport) return transport;

      const ready = wifi && typeof wifi.rdy === 'boolean'
        ? wifi.rdy
        : !!domainReady;
      if (!ready) return '';

      const runtimeType = normalizeNetworkType(wifi && wifi.typ);
      if (runtimeType) return runtimeType;

      const mode = normalizeNetworkMode(networkMode);
      if (mode === 'ethernet') return 'ethernet';
      if (mode === 'station') return 'wifi';
      return '';
    }

    function currentFlowNetworkType() {
      try {
        const wifiDomain = (flowStatusDomainCache.wifi && flowStatusDomainCache.wifi.data && flowStatusDomainCache.wifi.data.ok === true)
          ? flowStatusDomainCache.wifi.data
          : null;
        const wifi = (wifiDomain && wifiDomain.wifi && typeof wifiDomain.wifi === 'object') ? wifiDomain.wifi : null;
        const type = effectiveNetworkType(wifi, !!wifiDomain);
        if (type) return type;
      } catch (err) {
      }
      const transport = normalizeNetworkType(networkTransport);
      if (transport) return transport;
      const mode = normalizeNetworkMode(networkMode);
      if (mode === 'ethernet') return 'ethernet';
      if (mode === 'station') return 'wifi';
      return '';
    }

    function currentFlowNetworkIcon() {
      return currentFlowNetworkType() === 'ethernet' ? 'settings_ethernet' : 'wifi';
    }

    function isHeaderWifiConnected() {
      try {
        const wifiDomain = (flowStatusDomainCache.wifi && flowStatusDomainCache.wifi.data && flowStatusDomainCache.wifi.data.ok === true)
          ? flowStatusDomainCache.wifi.data
          : null;
        const wifi = (wifiDomain && wifiDomain.wifi && typeof wifiDomain.wifi === 'object') ? wifiDomain.wifi : null;
        if (wifi && typeof wifi.rdy === 'boolean') return wifi.rdy;
      } catch (err) {
      }
      if (normalizeNetworkType(networkTransport)) return true;
      const mode = normalizeNetworkMode(networkMode);
      return mode === 'station' || mode === 'ethernet';
    }

    function refreshAppHeader(pageId) {
      const activePage = pageId || getActivePageId();
      const label = resolvePageMenuLabel(activePage) || webProfileName || 'flow.io';
      if (desktopPageTitle) {
        desktopPageTitle.textContent = label;
      }
      if (headerWifiStatus) {
        headerWifiStatus.textContent = formatHeaderNetworkStatus();
      }
      if (headerNetworkIcon) {
        headerNetworkIcon.textContent = currentFlowNetworkIcon();
      }
      if (networkConfigIcon) {
        networkConfigIcon.textContent = currentFlowNetworkIcon();
      }
      if (applyNetworkIcon) {
        applyNetworkIcon.textContent = currentFlowNetworkType() === 'ethernet' ? 'settings_ethernet' : 'wifi_protected_setup';
      }
      if (headerWifiDot) {
        headerWifiDot.classList.toggle('is-connected', isHeaderWifiConnected());
      }
      renderHeaderReachability();
    }

    function refreshAppHeaderClock() {
      if (headerClockLabel) {
        const baseLabel = tr('header.time', 'Heure');
        headerClockLabel.textContent = currentFlowTimeSourceLabel
          ? baseLabel + ' (' + currentFlowTimeSourceLabel + ')'
          : baseLabel;
      }
      if (!headerClockStatus) return;
      headerClockStatus.textContent = new Date().toLocaleTimeString(currentWebLocaleTag());
    }

    function startAppHeaderClock() {
      refreshAppHeaderClock();
      if (appHeaderClockTimer || !headerClockStatus) return;
      appHeaderClockTimer = setInterval(refreshAppHeaderClock, 1000);
    }

    function syncHeaderTimeSourceFromSystemDomain() {
      try {
        const systemDomain = (flowStatusDomainCache.system && flowStatusDomainCache.system.data && flowStatusDomainCache.system.data.ok === true)
          ? flowStatusDomainCache.system.data
          : null;
        const time = (systemDomain && systemDomain.time && typeof systemDomain.time === 'object') ? systemDomain.time : null;
        const nextTimeLabel = flowTimeHeaderLabel(time);
        if (nextTimeLabel) {
          currentFlowTimeSourceLabel = nextTimeLabel;
          refreshAppHeaderClock();
        }
      } catch (err) {
      }
    }

    function renderHeaderReachability() {
      const unreachable = deviceReachabilityMisses >= deviceReachabilityLostThreshold;
      const reachable = deviceReachabilityReachable && !unreachable;
      if (headerDeviceStatus) {
        headerDeviceStatus.textContent = unreachable
          ? tr('header.device.unreachable', 'Non joignable')
          : (reachable ? tr('header.device.reachable', 'Joignable') : tr('header.device.pending', 'Vérification...'));
      }
      if (headerReachabilityDot) {
        headerReachabilityDot.classList.toggle('is-reachable', reachable);
        headerReachabilityDot.classList.toggle('is-pending', !reachable && !unreachable);
        headerReachabilityDot.classList.toggle('is-unreachable', unreachable);
      }
    }

    async function fetchHeaderReachabilityHello() {
      const supportsAbort = typeof AbortController === 'function';
      const controller = supportsAbort ? new AbortController() : null;
      const timeoutId = controller
        ? setTimeout(() => {
            try {
              controller.abort();
            } catch (err) {
            }
          }, deviceReachabilityFetchTimeoutMs)
        : null;
      try {
        const res = await fetch('/api/web/meta', {
          cache: 'no-store',
          signal: controller ? controller.signal : undefined
        });
        if (!res.ok) throw new Error('hello_http_' + res.status);
        const data = await res.json().catch(() => null);
        if (!data || data.ok !== true) throw new Error('hello_payload');
        syncRemoteDisplayPage(data);
      } finally {
        if (timeoutId) clearTimeout(timeoutId);
      }
    }

    async function probeHeaderReachability() {
      if (deviceReachabilityInFlight) return;
      deviceReachabilityInFlight = true;
      try {
        await fetchHeaderReachabilityHello();
        deviceReachabilityMisses = 0;
        deviceReachabilityReachable = true;
      } catch (err) {
        deviceReachabilityMisses = Math.min(deviceReachabilityLostThreshold, deviceReachabilityMisses + 1);
      } finally {
        deviceReachabilityInFlight = false;
        renderHeaderReachability();
      }
    }

    function startHeaderReachabilityProbe() {
      const initialMeta = freshBootstrapWebMeta();
      if (initialMeta) {
        syncRemoteDisplayPage(initialMeta);
        deviceReachabilityMisses = 0;
        deviceReachabilityReachable = true;
        renderHeaderReachability();
      } else {
        renderHeaderReachability();
        probeHeaderReachability().catch(() => {});
      }
      if (deviceReachabilityTimer || !headerDeviceStatus) return;
      deviceReachabilityTimer = setInterval(() => {
        if (document.hidden) return;
        probeHeaderReachability().catch(() => {});
        refreshAppHeaderTime(false).catch(() => {});
      }, deviceReachabilityProbeMs);
    }

    async function refreshAppHeaderWifi(forceRefresh) {
      try {
        await fetchFlowStatusDomain('wifi', !!forceRefresh, 'header');
      } catch (err) {
      }
      refreshAppHeader(getActivePageId());
    }

    async function refreshAppHeaderTime(forceRefresh) {
      try {
        await fetchFlowStatusDomain('system', !!forceRefresh, 'header');
        syncHeaderTimeSourceFromSystemDomain();
      } catch (err) {
      }
      refreshAppHeaderClock();
    }

    function syncMobileTopbarTitle(pageId) {
      if (!mobileTopbarTitle) return;
      const label = resolvePageMenuLabel(pageId) || webProfileName;
      mobileTopbarTitle.textContent = label;
      refreshAppHeader(pageId);
    }

    function formatInfoBytes(value) {
      const n = Number(value);
      if (!Number.isFinite(n) || n < 0) return '-';
      if (n >= 1024 * 1024) return (n / (1024 * 1024)).toFixed(2) + ' MB';
      if (n >= 1024) return (n / 1024).toFixed(1) + ' kB';
      return String(Math.trunc(n)) + ' B';
    }

    function formatInfoUptime(ms) {
      const totalMs = Number(ms);
      if (!Number.isFinite(totalMs) || totalMs < 0) return '-';
      const totalSec = Math.floor(totalMs / 1000);
      const d = Math.floor(totalSec / 86400);
      const h = Math.floor((totalSec % 86400) / 3600);
      const m = Math.floor((totalSec % 3600) / 60);
      const s = totalSec % 60;
      if (d > 0) return d + 'j ' + h + 'h ' + m + 'm';
      if (h > 0) return h + 'h ' + m + 'm';
      if (m > 0) return m + 'm ' + s + 's';
      return s + 's';
    }

    function deriveInfoPressure(heap) {
      const free = Number(heap && heap.free) || 0;
      const largest = Number(heap && heap.largest) || 0;
      const frag = Number(heap && heap.frag) || 0;

      // Local nominal profile (ESP32 sans PSRAM):
      // - state is derived from current free/largest/frag only
      // - min_free is informational and intentionally excluded from pressure state
      // - each level requires all criteria to avoid false positives near nominal baseline
      if (free < 20000 && largest < 8000 && frag > 45) return 'panic';
      if (free < 24000 && largest < 12000 && frag > 35) return 'critical';
      if (free < 28000 && largest < 16000 && frag > 28) return 'shedding';
      if (free < 30000 && largest < 20000 && frag > 20) return 'constrained';
      return 'normal';
    }

    function buildInfoMetricRow(title, value) {
      const esc = (input) => String(input || '-')
        .replace(/&/g, '&amp;')
        .replace(/</g, '&lt;')
        .replace(/>/g, '&gt;')
        .replace(/"/g, '&quot;')
        .replace(/'/g, '&#39;');
      return (
        '<div class="info-row">' +
          '<span class="info-row-key">' + esc(title || '') + '</span>' +
          '<span class="info-row-value">' + esc(value || '-') + '</span>' +
        '</div>'
      );
    }

    function splitInfoFirmwareVersion(fullVersion) {
      const raw = String(fullVersion || '').trim();
      if (!raw || raw === '-') return { version: '-', build: '-' };
      const plusIndex = raw.indexOf('+');
      if (plusIndex < 0) return { version: raw, build: '-' };
      return {
        version: raw.slice(0, plusIndex).trim() || '-',
        build: formatInfoBuildStamp(raw.slice(plusIndex + 1))
      };
    }

    function formatInfoBuildStamp(stamp) {
      const raw = String(stamp || '').trim();
      const match = raw.match(/^(\d{4})(\d{2})(\d{2})[._-]?(\d{2})(\d{2})(\d{2})?$/);
      if (match) return match[1] + '.' + match[2] + '.' + match[3] + '-' + match[4] + match[5];
      return raw || '-';
    }

    function normalizeInfoMac(mac) {
      const raw = String(mac || '').trim();
      return raw ? raw.toUpperCase() : '-';
    }

    function setInfoFlowDomainLoading(domainKey, loading) {
      if (!Object.prototype.hasOwnProperty.call(infoFlowDomainLoading, domainKey)) return;
      const isLoading = !!loading;
      infoFlowDomainLoading[domainKey] = isLoading;
      const node = infoFlowLoaderNodes[domainKey];
      if (!node) return;
      node.classList.toggle('is-loading', isLoading);
      node.disabled = isLoading;
      node.setAttribute('aria-busy', isLoading ? 'true' : 'false');
    }

    function infoFlowDomainLabel(domainKey) {
      if (domainKey === 'system') return tr('info.flowSystem', 'Système flow.io');
      if (domainKey === 'wifi') return tr('info.flowNetwork', tr('info.flowWifi', 'Réseau flow.io'));
      if (domainKey === 'mqtt') return tr('info.flowMqtt', 'MQTT flow.io');
      return formatRuntimeDomainLabel(domainKey);
    }

    function updateInfoLoadButtonsText() {
      const keys = Object.keys(infoFlowLoaderNodes);
      keys.forEach((domainKey) => {
        const node = infoFlowLoaderNodes[domainKey];
        if (!node) return;
        const label = tr('info.loadDomain', 'Charger');
        const domain = infoFlowDomainLabel(domainKey);
        const text = label + ' ' + domain;
        node.setAttribute('title', text);
        node.setAttribute('aria-label', text);
      });
    }

    function infoRuntimeValueMap(values) {
      const map = new Map();
      (Array.isArray(values) ? values : []).forEach((item) => {
        if (!item || typeof item !== 'object') return;
        const id = Number(item.id);
        if (!Number.isFinite(id) || id <= 0) return;
        map.set(id, item);
      });
      return map;
    }

    function infoRuntimeValueAvailable(item) {
      if (!item || typeof item !== 'object') return false;
      if (item.status === 'unavailable' || item.status === 'not_found') return false;
      return Object.prototype.hasOwnProperty.call(item, 'value');
    }

    function infoRuntimeValue(valueById, runtimeId, fallback) {
      const item = valueById.get(Number(runtimeId));
      return infoRuntimeValueAvailable(item) ? item.value : fallback;
    }

    function cacheInfoRuntimeDomain(domainKey, entries, values) {
      const cacheEntry = flowStatusDomainCache[domainKey];
      if (!cacheEntry) return null;

      const domainEntries = Array.isArray(entries) ? entries : [];
      const valueById = infoRuntimeValueMap(values);
      const hasAnyValue = domainEntries.some((entry) => {
        const id = Number(entry && entry.id);
        if (!Number.isFinite(id) || id <= 0) return false;
        return infoRuntimeValueAvailable(valueById.get(id));
      });
      let data = {
        ok: false,
        err: {
          code: domainEntries.length ? 'RuntimeUnavailable' : 'RuntimeIdsMissing',
          where: 'info.runtime.' + domainKey
        }
      };

      if (hasAnyValue && domainKey === 'system') {
        data = {
          ok: true,
          fw: infoRuntimeValue(valueById, 1801, ''),
          upms: infoRuntimeValue(valueById, 1802, 0),
          time: {
            rdy: !!infoRuntimeValue(valueById, 1301, false),
            src: infoRuntimeValue(valueById, 1302, 'none'),
            qlt: infoRuntimeValue(valueById, 1303, '')
          },
          heap: {
            free: infoRuntimeValue(valueById, 1803, 0),
            min_free: infoRuntimeValue(valueById, 1804, 0)
          }
        };
      } else if (hasAnyValue && domainKey === 'wifi') {
        const previousWifi = (cacheEntry.data && cacheEntry.data.ok === true && cacheEntry.data.wifi && typeof cacheEntry.data.wifi === 'object')
          ? cacheEntry.data.wifi
          : {};
        const previousMac = normalizeInfoMac(previousWifi.mac);
        const rssiItem = valueById.get(1003);
        data = {
          ok: true,
          wifi: {
            rdy: !!infoRuntimeValue(valueById, 1001, false),
            typ: infoRuntimeValue(valueById, 1004, 'wifi'),
            ip: normalizeIpValue(infoRuntimeValue(valueById, 1002, '')),
            mac: previousMac !== '-' ? previousMac : '',
            rssi: infoRuntimeValue(valueById, 1003, null),
            hrss: infoRuntimeValueAvailable(rssiItem)
          }
        };
      } else if (hasAnyValue && domainKey === 'mqtt') {
        data = {
          ok: true,
          mqtt: {
            rdy: !!infoRuntimeValue(valueById, 2101, false),
            srv: infoRuntimeValue(valueById, 2102, ''),
            rxdrp: infoRuntimeValue(valueById, 2103, 0),
            prsf: infoRuntimeValue(valueById, 2104, 0),
            hndf: infoRuntimeValue(valueById, 2105, 0),
            ovr: infoRuntimeValue(valueById, 2106, 0)
          }
        };
      }

      cacheEntry.data = data;
      cacheEntry.fetchedAt = Date.now();
      return data;
    }

    async function refreshInfoFlowDomain(domainKey, forceRefresh) {
      if (!isInfoPageVisible()) return null;
      const cleanDomain = String(domainKey || '').trim().toLowerCase();
      if (!infoFlowDomainKeys.includes(cleanDomain)) return null;
      const cacheEntry = flowStatusDomainCache[cleanDomain];
      const cacheValid = isFlowStatusDomainCacheValid(cleanDomain);
      const shouldFetch = !!forceRefresh || !cacheValid || !(cacheEntry && cacheEntry.data);
      if (!shouldFetch) {
        renderInfoPanel();
        return cacheEntry ? cacheEntry.data : null;
      }

      setInfoFlowDomainLoading(cleanDomain, true);
      try {
        flowStatusDebugLog('info domain fetch start', {
          domain: cleanDomain,
          endpoint: '/api/runtime/values',
          force: !!forceRefresh
        });
        const entries = Array.isArray(infoRuntimeDomainEntries[cleanDomain])
          ? infoRuntimeDomainEntries[cleanDomain]
          : [];
        const ids = entries.map((entry) => Number(entry && entry.id)).filter((id) => Number.isFinite(id) && id > 0);
        const values = ids.length ? await fetchRuntimeValues(ids) : [];
        cacheInfoRuntimeDomain(cleanDomain, entries, values);
        infoFlowLastSuccessAt = Date.now();
        renderInfoPanel();
        const nextEntry = flowStatusDomainCache[cleanDomain];
        return nextEntry ? nextEntry.data : null;
      } finally {
        setInfoFlowDomainLoading(cleanDomain, false);
      }
    }

    async function refreshInfoFlowDomains(forceRefresh) {
      if (!isInfoPageVisible()) return null;
      const refreshWindowMs = (
        !document.hidden && getActivePageId() === 'page-info'
      ) ? infoFlowRefreshActiveMs : infoFlowRefreshIdleMs;
      const now = Date.now();
      if (infoFlowRefreshPromise) {
        return infoFlowRefreshPromise;
      }
      if (!forceRefresh && (now - infoFlowLastAttemptAt) < refreshWindowMs) {
        return null;
      }
      infoFlowLastAttemptAt = now;

      const promise = (async () => {
        for (const domainKey of infoFlowDomainKeys) {
          try {
            await refreshInfoFlowDomain(domainKey, !!forceRefresh);
          } catch (err) {
          }
        }
      })();

      infoFlowRefreshPromise = promise.finally(() => {
        infoFlowRefreshPromise = null;
        renderInfoPanel();
      });
      return infoFlowRefreshPromise;
    }

    function renderInfoMetricRows(node, rows) {
      if (!node) return;
      const safeRows = Array.isArray(rows) ? rows : [];
      node.innerHTML = safeRows.map((row) => buildInfoMetricRow(row[0], row[1])).join('');
    }

    function formatInfoBoolean(value, trueText, falseText) {
      if (typeof value !== 'boolean') return '-';
      return value ? (trueText || tr('info.state.connected', 'Connecté')) : (falseText || tr('info.state.disconnected', 'Déconnecté'));
    }

    function formatInfoDbm(value) {
      const n = Number(value);
      return Number.isFinite(n) ? (String(Math.trunc(n)) + ' dBm') : '-';
    }

    function formatInfoCount(value) {
      const n = Number(value);
      return Number.isFinite(n) ? String(Math.trunc(n)) : '-';
    }

    function formatInfoHealthDuration(us) {
      if (!Number.isFinite(us) || us < 0) return '-';
      if (us < 1000) return formatInfoCount(us) + ' µs';
      if (us < 1000000) {
        return (us / 1000).toLocaleString(currentWebLocaleTag(), { maximumFractionDigits: 2 }) + ' ms';
      }
      return formatRuntimeDurationMs(us / 1000);
    }

    function renderInfoHealth() {
      if (!infoHealthStatus) return;
      const snapshot = infoHealthData;
      const tasks = snapshot && snapshot.tasks;
      const eventBus = snapshot && snapshot.event_bus;
      let status = tr('info.health.waiting', 'En attente du premier relevé.');
      if (infoHealthFetchFailed) {
        status = tasks || eventBus
          ? tr('info.health.stale', 'Actualisation indisponible. Dernier relevé affiché.')
          : tr('info.health.unavailable', 'Mesures de santé indisponibles.');
      } else if (tasks || eventBus) {
        status = tr('info.health.age', 'Âge du relevé : {age} · Cumuls depuis le démarrage')
          .replace('{age}', formatRuntimeDurationMs(snapshot.sample_age_ms));
      }
      if (infoHealthStatus.textContent !== status) infoHealthStatus.textContent = status;

      infoTaskHealth.hidden = !tasks;
      if (tasks) {
        const lowest = tasks.lowest_stack;
        const longest = tasks.longest_work;
        let margin = lowest
          ? lowest.task + ' · ' + formatInfoCount(lowest.free_b) + ' / ' + formatInfoCount(lowest.threshold_b) + ' B'
          : '-';
        if (lowest && Number.isFinite(lowest.sample_age_ms)) {
          margin += ' · ' + tr('info.health.stackAge', 'Mesuré il y a {age}')
            .replace('{age}', formatRuntimeDurationMs(lowest.sample_age_ms));
        }
        renderInfoMetricRows(infoTaskHealthRows, [
          [tr('info.health.running', 'Tâches en cours'), formatInfoCount(tasks.running)],
          [tr('info.health.lowStacks', 'Piles sous le seuil'), formatInfoCount(tasks.below_stack)],
          [tr('info.health.lowestStack', 'Marge la plus faible (libre / seuil)'), margin],
          [tr('info.health.lateStarts', 'Réveils tardifs'), formatInfoCount(tasks.late_starts)],
          [tr('info.health.overruns', 'Budgets de travail dépassés'), formatInfoCount(tasks.work_overruns)],
          [tr('info.health.longestWork', 'Travail le plus long'), longest
            ? longest.task + ' · ' + formatInfoHealthDuration(longest.duration_us) : '-']
        ]);
      }
      infoEventBusHealth.hidden = !eventBus;
      if (eventBus) {
        const capacity = formatInfoCount(eventBus.capacity);
        renderInfoMetricRows(infoEventBusHealthRows, [
          [tr('info.health.queued', 'Occupation'), formatInfoCount(eventBus.queued) + ' / ' + capacity],
          [tr('info.health.peak', 'Pic d’occupation'), formatInfoCount(eventBus.peak) + ' / ' + capacity],
          [tr('info.health.oldest', 'Âge de l’événement en tête'), formatInfoHealthDuration(eventBus.oldest_age_us)],
          [tr('info.health.delay', 'Latence maximale en file'), formatInfoHealthDuration(eventBus.max_delay_us)],
          [tr('info.health.drops', 'Publications perdues'), formatInfoCount(eventBus.drops)],
          [tr('info.health.controlDrops', 'Dont événements de contrôle'), formatInfoCount(eventBus.control_drops)],
          [tr('info.health.retries', 'Tentatives à rejouer'), formatInfoCount(eventBus.retries)]
        ]);
      }
    }

    async function refreshInfoHealth() {
      if (!isInfoPageVisible() || !infoHealthDialog?.open) return;
      if (infoHealthRefreshPromise) return infoHealthRefreshPromise;

      infoHealthRefreshPromise = fetchOkJson('/api/system/health', { cache: 'no-store' }, 'system health')
        .then((data) => {
          infoHealthData = data;
          infoHealthFetchFailed = false;
        })
        .catch(() => {
          infoHealthFetchFailed = true;
        })
        .finally(() => {
          infoHealthRefreshPromise = null;
          renderInfoHealth();
        });
      return infoHealthRefreshPromise;
    }

    function openInfoHealthDialog() {
      if (!infoHealthDialog || infoHealthDialog.open) return;
      renderInfoHealth();
      infoHealthDialog.showModal();
      return refreshInfoHealth();
    }

    function formatInfoNetworkType(value) {
      const normalized = normalizeNetworkType(value);
      if (normalized === 'ethernet') return tr('info.netType.ethernet', 'Ethernet');
      if (normalized === 'wifi') return tr('info.netType.wifi', 'Wifi');
      const raw = String(value || '').trim().toLowerCase();
      if (!raw || raw === 'none' || raw === 'ap' || raw === 'accesspoint' || raw === 'access_point') {
        return tr('info.state.disconnected', 'Déconnecté');
      }
      return raw ? raw : '-';
    }

    function formatInfoDisplay() {
      if (nextionDisplayRemote) return tr('info.display.nextionRemote', 'Nextion Distant');
      if (nextionDisplayPresent) return tr('info.display.nextionLocal', 'Nextion Local');
      return tr('info.display.absent', 'Absent');
    }

    function renderInfoPanel() {
      const systemDomain = (flowStatusDomainCache.system && flowStatusDomainCache.system.data && flowStatusDomainCache.system.data.ok === true)
        ? flowStatusDomainCache.system.data
        : null;
      const flowHeap = (systemDomain && systemDomain.heap && typeof systemDomain.heap === 'object') ? systemDomain.heap : {};

      const wifiDomain = (flowStatusDomainCache.wifi && flowStatusDomainCache.wifi.data && flowStatusDomainCache.wifi.data.ok === true)
        ? flowStatusDomainCache.wifi.data
        : null;
      const wifi = (wifiDomain && wifiDomain.wifi && typeof wifiDomain.wifi === 'object') ? wifiDomain.wifi : {};

      const mqttDomain = (flowStatusDomainCache.mqtt && flowStatusDomainCache.mqtt.data && flowStatusDomainCache.mqtt.data.ok === true)
        ? flowStatusDomainCache.mqtt.data
        : null;
      const mqtt = (mqttDomain && mqttDomain.mqtt && typeof mqttDomain.mqtt === 'object') ? mqttDomain.mqtt : {};
      const time = (systemDomain && systemDomain.time && typeof systemDomain.time === 'object') ? systemDomain.time : null;
      if (time) {
        syncHeaderTimeSourceFromSystemDomain();
      }
      const fullFirmware = systemDomain ? fmtFlowStatusVal(systemDomain.fw) : (localFirmwareVersion || '-');
      const firmwareParts = splitInfoFirmwareVersion(fullFirmware);
      const currentMac = wifiDomain ? normalizeInfoMac(wifi.mac) : '-';
      if (currentMac !== '-') infoLastMac = currentMac;
      const mac = currentMac !== '-' ? currentMac : infoLastMac;
      const deviceName = String(systemDomain && systemDomain.devicename ? systemDomain.devicename : webDeviceName || 'flowio').trim() || 'flowio';
      const infoNetworkType = effectiveNetworkType(wifi, !!wifiDomain);
      const infoRows = [
        [tr('info.row.deviceName', 'Nom de l’appareil'), deviceName],
        [tr('info.row.firmwareVersion', 'Version firmware'), firmwareParts.version],
        [tr('info.row.buildVersion', 'Version build'), firmwareParts.build],
        [tr('info.row.uptime', 'Uptime'), systemDomain ? formatInfoUptime(systemDomain.upms) : formatInfoUptime(localUptimeMs)],
        [tr('info.row.ip', 'Adresse IP'), wifiDomain ? normalizeIpValue(wifi.ip) : '-'],
        [tr('info.row.mac', 'Adresse MAC'), mac],
        [tr('info.row.networkType', 'Type réseau'), wifiDomain ? formatInfoNetworkType(infoNetworkType) : '-'],
        [tr('info.row.signal', 'Signal'), (wifiDomain && wifi.hrss) ? formatInfoDbm(wifi.rssi) : '-'],
        [tr('info.row.mqtt', 'MQTT'), mqttDomain ? formatInfoBoolean(!!mqtt.rdy, tr('info.state.connected', 'Connecté'), tr('info.state.disconnected', 'Déconnecté')) : '-'],
        [tr('info.row.display', 'Ecran'), formatInfoDisplay()],
        [tr('info.row.time', 'Heure'), time ? flowTimeStatusLabel(time) : '-']
      ];
      if (systemDomain) {
        infoRows.push([tr('info.row.heapFree', 'Heap libre'), formatInfoBytes(flowHeap.free)]);
      }
      renderInfoMetricRows(infoGrid, infoRows);

      if (infoStatusChip) {
        infoStatusChip.textContent = tr('info.updatedAt', 'Mise à jour') + ': ' + new Date().toLocaleTimeString(currentWebLocaleTag());
      }
      refreshAppHeader(getActivePageId());
    }

    function isDrawerExpanded() {
      return isMobileLayout()
        ? drawer.classList.contains('mobile-open')
        : !drawer.classList.contains('collapsed');
    }

    function setMobileDrawerOpen(open) {
      drawer.classList.toggle('mobile-open', open);
      overlay.classList.toggle('visible', open);
    }

    function closeMobileDrawer() {
      if (isMobileLayout()) {
        setMobileDrawerOpen(false);
      }
    }

    function currentUpgradeStatusPollDelayMs() {
      const current = readUpgradeUiSession();
      const phase = String(current && current.phase ? current.phase : 'idle');
      if (current && (current.awaitingReconnect || phase === 'reboot' || phase === 'reconnect')) {
        return upgradeStatusPollReconnectMs;
      }
      if (phase === 'target' || phase === 'download' || phase === 'flash') {
        return upgradeStatusPollActiveMs;
      }
      if (phase === 'done') return upgradeStatusPollDoneMs;
      if (phase === 'error') return upgradeStatusPollErrorMs;
      return upgradeStatusPollIdleMs;
    }

    function scheduleNextUpgradeStatusPoll(delayMs) {
      if (document.hidden || getActivePageId() !== 'page-system') return;
      const nextDelay = Math.max(0, Number.isFinite(delayMs) ? delayMs : currentUpgradeStatusPollDelayMs());
      upgradeStatusPoller.schedule(nextDelay);
    }

    async function pollUpgradeStatusTick() {
      if (document.hidden || getActivePageId() !== 'page-system') return;
      await refreshUpgradeStatus();
      scheduleNextUpgradeStatusPoll();
    }

    function startUpgradeStatusPolling(immediate) {
      if (immediate) {
        scheduleNextUpgradeStatusPoll(0);
        return;
      }
      scheduleNextUpgradeStatusPoll();
    }

    function stopUpgradeStatusPolling() {
      upgradeStatusPoller.stop();
    }

    function isInfoPageVisible() {
      return !document.hidden && getActivePageId() === 'page-info';
    }

    async function pollInfoRuntimeTick() {
      if (!isInfoPageVisible()) {
        stopInfoPolling();
        return;
      }
      try {
        await refreshInfoFlowDomains(true);
      } catch (err) {
      }
      await refreshInfoHealth();
      renderInfoPanel();
    }

    async function pollInfoLocalTick() {
      if (!isInfoPageVisible()) {
        stopInfoPolling();
        return;
      }
      try {
        await loadWebMeta({ skipDrawerRuntimeRender: true });
      } catch (err) {
      }
      renderInfoPanel();
    }

    function startInfoPolling() {
      if (!isInfoPageVisible()) return;
      infoRuntimePoller.start();
      infoLocalPoller.start();
    }

    function stopInfoPolling() {
      infoRuntimePoller.stop();
      infoLocalPoller.stop();
    }

    let flowRemoteFetchQueue = Promise.resolve();

    function fetchFlowRemoteQueued(url, options) {
      const queued = flowRemoteFetchQueue
        .catch(() => {})
        .then(() => fetchWithBusyRetry(url, options));
      flowRemoteFetchQueue = queued.catch(() => {});
      return queued;
    }

    function waitMs(ms) {
      return new Promise((resolve) => setTimeout(resolve, ms));
    }

    function isPageActive(pageId) {
      const el = document.getElementById(pageId);
      return !!(el && el.classList.contains('active'));
    }

    function stopFlowStatusLiveTimer() {
      if (!flowStatusLiveTimer) return;
      clearInterval(flowStatusLiveTimer);
      flowStatusLiveTimer = null;
    }

    function schedulePageTask(pageId, token, delayMs, task) {
      const run = () => {
        if (token !== pageLoadToken || !isPageActive(pageId)) return;
        Promise.resolve().then(task).catch(() => {});
      };
      if (delayMs > 0) {
        setTimeout(run, delayMs);
      } else {
        run();
      }
    }

    // History is fetched only on entry or explicit refresh, never polled.
    const historyView = { values: [], controller: null, sequence: 0 };
    const historySvgNamespace = 'http://www.w3.org/2000/svg';
    let historyValueView = 'chart';
    let historyValueData = null;
    const historyText = (key, fallback) => tr('history.' + key, fallback);
    function historyNumber(value, unit = '', digits = 1) {
      return value === null || value === undefined || !Number.isFinite(Number(value))
        ? '—' : new Intl.NumberFormat(currentWebLocaleTag(), { maximumFractionDigits: digits }).format(Number(value)) + (unit ? ' ' + unit : '');
    }
    function historyCell(row, value, header = false) {
      const cell = document.createElement(header ? 'th' : 'td');
      cell.textContent = value;
      if (header) cell.scope = 'col';
      row.appendChild(cell); return cell;
    }
    function historyTable(target, headings, rows) {
      target.replaceChildren();
      const table = document.createElement('table'); table.className = 'history-table';
      const head = table.createTHead().insertRow(); headings.forEach(value => historyCell(head, value, true));
      const body = table.createTBody();
      rows.forEach(values => { const row = body.insertRow(); values.forEach(value => historyCell(row, value)); });
      target.appendChild(table); return body;
    }
    function historyDayStart(age) {
      for (const value of historyView.values) {
        const entry = value.days && value.days[age];
        if (entry && entry.start) return Number(entry.start);
      }
      return 0;
    }
    function historyDayLabel(age) {
      const start = historyDayStart(age);
      if (!start) return historyText('day', 'Jour') + ' -' + age;
      return new Intl.DateTimeFormat(currentWebLocaleTag(), { day: 'numeric', month: 'short', timeZone: 'UTC' })
        .format(new Date(start * 1000));
    }
    function historyEntryDate(entry) {
      if (!entry || !entry.start) return '';
      return new Intl.DateTimeFormat(currentWebLocaleTag(), { dateStyle: 'full', timeZone: 'UTC' })
        .format(new Date(Number(entry.start) * 1000));
    }
    function historyAmount(mode, entry) {
      return entry ? (mode === 2 ? entry.delta : entry.average) : null;
    }
    function showHistoryDetail(name, subtitle, rows) {
      const dialog = document.getElementById('historyDetailDialog');
      if (!dialog) return;
      document.getElementById('historyDetailName').textContent = name;
      document.getElementById('historyDetailDate').textContent = subtitle;
      historyTable(document.getElementById('historyDetailBody'), [historyText('measure', 'Mesure'), historyText('value', 'Valeur')], rows);
      if (typeof dialog.showModal === 'function') dialog.showModal();
    }
    function historyRecordRows(mode, entry) {
      const counter = mode === 2;
      const rows = [[historyText(counter ? 'delta' : 'average', counter ? 'Variation' : 'Moyenne'),
        historyNumber(historyAmount(mode, entry), '', 3)]];
      if (!counter) rows.push(['Min', historyNumber(entry.min, '', 3)], ['Max', historyNumber(entry.max, '', 3)]);
      rows.push([historyText('coverage', 'Couverture'),
        historyNumber(entry.coverage_ms == null ? null : entry.coverage_ms / 60000, 'min', 1)]);
      if (entry.discontinuities) rows.push([historyText('reset', 'Ruptures'), String(entry.discontinuities)]);
      return rows;
    }
    function historySvgElement(name, attributes) {
      const element = document.createElementNS(historySvgNamespace, name);
      if (attributes) for (const key of Object.keys(attributes)) element.setAttribute(key, attributes[key]);
      return element;
    }
    function historyHourLabel(record) {
      const start = Number(record.start_utc || 0);
      if (!start) return '—';
      return new Intl.DateTimeFormat(currentWebLocaleTag(), { day: 'numeric', month: 'short', hour: '2-digit', timeZone: 'UTC' })
        .format(new Date(start * 1000));
    }
    function historyHourTick(record) {
      const start = Number(record.start_utc || 0);
      if (!start) return '';
      return new Intl.DateTimeFormat(currentWebLocaleTag(), { hour: '2-digit', minute: '2-digit', timeZone: 'UTC' })
        .format(new Date(start * 1000));
    }
    function renderHistoryWeek() {
      const headings = [historyText('value', 'Valeur')];
      for (let age = 7; age >= 0; age--) headings.push(historyDayLabel(age));
      const rows = historyView.values.map(value => {
        const cells = [value.name || ('#' + value.id)];
        for (let age = 7; age >= 0; age--) {
          cells.push(historyNumber(historyAmount(value.mode, value.days && value.days[age]), '', 3));
        }
        return cells;
      });
      const body = historyTable(document.getElementById('historyDays'), headings, rows);
      [...body.rows].forEach((row, index) => {
        const value = historyView.values[index];
        for (let age = 7, col = 1; age >= 0; age--, col++) {
          const entry = value.days && value.days[age];
          if (!entry) continue;
          const button = document.createElement('button');
          button.type = 'button'; button.className = 'history-cell-btn';
          button.textContent = row.cells[col].textContent;
          button.setAttribute('aria-label', (value.name || ('#' + value.id)) + ' · ' + historyDayLabel(age));
          button.addEventListener('click', () => showHistoryDetail(value.name || ('#' + value.id), historyEntryDate(entry), historyRecordRows(value.mode, entry)));
          row.cells[col].replaceChildren(button);
        }
      });
    }
    function renderHistoryValueTable(host, data) {
      const records = data.records || [];
      const counter = data.mode === 2;
      const unit = ['', historyText('pulses', 'impulsions'), historyText('pulsesMinute', 'impulsions/min')][data.unit || 0] || '';
      const headings = [historyText('periodUtc', 'Période (UTC)'), (counter ? historyText('delta', 'Variation') : historyText('average', 'Moyenne')) + (unit ? ' · ' + unit : ''),
        counter ? historyText('continuity', 'Continuité') : 'Min / Max', historyText('coverage', 'Couverture')];
      const body = historyTable(host, headings, records.map(record => {
        const flags = [];
        if (record.discontinuities) flags.push(historyText('reset', 'Ruptures') + ': ' + record.discontinuities);
        if (record.boundary_uncertain) flags.push(historyText('uncertain', 'Répartition entre périodes incertaine'));
        const amount = counter && data.type === 3 ? record.raw_delta : historyNumber(counter ? record.delta : record.average, '', 3);
        return [new Date(record.start_utc * 1000).toLocaleString(currentWebLocaleTag(), { timeZone: 'UTC' }) + (record.current ? ' · ' + historyText('ongoing', 'En cours') : ''),
          amount, counter ? flags.join(' · ') || '—' : historyNumber(record.min, '', 3) + ' / ' + historyNumber(record.max, '', 3),
          counter ? '—' : historyNumber(record.coverage_ms / 60000, 'min', 1)];
      }));
      body.parentElement.createCaption().textContent = historyText('value', 'Valeur') + ' #' + data.id + ' · ' +
        (data.daily ? historyText('daily', 'Journalière') : historyText('hourly', 'Horaire'));
    }
    function renderHistoryChart(host, data) {
      const records = (data.records || []).slice().reverse();
      if (!records.length) { host.replaceChildren(); host.textContent = historyText('empty', 'Aucune période disponible pour cette valeur.'); return; }
      const counter = data.mode === 2;
      const value = record => counter ? Number(record.delta || 0) : Number(record.average || 0);
      const width = 720, height = 260, padLeft = 56, padRight = 12, padTop = 14, padBottom = 28;
      const plotWidth = width - padLeft - padRight, plotHeight = height - padTop - padBottom;
      let low, high;
      if (counter) {
        low = 0;
        high = Math.max(0, ...records.map(record => Number(record.delta) || 0));
        if (high < 1e-9) high = 1;
      } else {
        low = Math.min(...records.map(record => Number(record.min)));
        high = Math.max(...records.map(record => Number(record.max)));
        if (!Number.isFinite(low) || !Number.isFinite(high) || high - low < 1e-9) {
          low = Math.min(Number.isFinite(low) ? low : 0, 0) - 1;
          high = Math.max(Number.isFinite(high) ? high : 0, 0) + 1;
        }
        const configured = dataValueCatalog.find(entry => Number(entry.id) === Number(data.id));
        if (configured && configured.has_display_range === true &&
            Number.isFinite(Number(configured.display_min)) && Number.isFinite(Number(configured.display_max)) &&
            Number(configured.display_max) > Number(configured.display_min)) {
          low = Number(configured.display_min);
          high = Number(configured.display_max);
        }
      }
      const scaleY = v => {
        const clipped = Math.max(low, Math.min(high, Number(v)));
        return padTop + (high - clipped) / (high - low) * plotHeight;
      };
      const slot = plotWidth / records.length;
      const item = historyView.values.find(entry => Number(entry.id) === Number(data.id));
      const name = item ? (item.name || ('#' + data.id)) : ('#' + data.id);
      const svg = historySvgElement('svg', { viewBox: `0 0 ${width} ${height}`, class: 'history-chart', role: 'group', 'aria-label': name });
      const gridCount = 4;
      for (let i = 0; i <= gridCount; i++) {
        const y = padTop + plotHeight * i / gridCount;
        svg.appendChild(historySvgElement('line', { x1: padLeft, y1: y, x2: width - padRight, y2: y, class: 'grid' }));
        const label = historySvgElement('text', { x: padLeft - 6, y: y + 3, 'text-anchor': 'end' });
        label.textContent = historyNumber(low + (high - low) * (gridCount - i) / gridCount, '', 2);
        svg.appendChild(label);
      }
      records.forEach((record, index) => {
        const center = padLeft + slot * (index + 0.5);
        if (counter) {
          const top = scaleY(value(record));
          svg.appendChild(historySvgElement('rect', { x: center - Math.max(1, slot * 0.3), y: top, width: Math.max(2, slot * 0.6), height: Math.max(0, scaleY(0) - top), class: 'bar' }));
        } else {
          const previous = index > 0 ? value(records[index - 1]) : value(record);
          const trend = value(record) > previous ? 'up' : value(record) < previous ? 'down' : 'flat';
          svg.appendChild(historySvgElement('line', { x1: center, y1: scaleY(record.min), x2: center, y2: scaleY(record.max), class: 'range ' + trend }));
          const tick = Math.max(2, slot * 0.3);
          svg.appendChild(historySvgElement('line', { x1: center - tick, y1: scaleY(value(record)), x2: center + tick, y2: scaleY(value(record)), class: 'avg' }));
        }
        const hit = historySvgElement('rect', { x: padLeft + slot * index, y: padTop, width: slot, height: plotHeight, class: 'hit', role: 'button', tabindex: '0' });
        const title = historySvgElement('title');
        title.textContent = historyHourLabel(record) + ' · ' + historyRecordRows(data.mode, record).map(row => row[0] + ' ' + row[1]).join(' · ');
        hit.appendChild(title);
        const open = () => showHistoryDetail(name, historyHourLabel(record), historyRecordRows(data.mode, record));
        hit.addEventListener('click', open);
        hit.addEventListener('keydown', event => { if (event.key === 'Enter' || event.key === ' ') { event.preventDefault(); open(); } });
        svg.appendChild(hit);
      });
      records.forEach((record, index) => {
        if (index % 6 !== 0 && index !== records.length - 1) return;
        const label = historySvgElement('text', { x: padLeft + slot * (index + 0.5), y: height - 8, 'text-anchor': 'middle' });
        label.textContent = historyHourTick(record);
        svg.appendChild(label);
      });
      host.replaceChildren(svg);
    }
    function renderHistoryValue() {
      const host = document.getElementById('historyValues');
      if (!host || !historyValueData) return;
      if (historyValueView === 'table') renderHistoryValueTable(host, historyValueData);
      else renderHistoryChart(host, historyValueData);
    }
    function setHistoryValueView(view) {
      historyValueView = view === 'table' ? 'table' : 'chart';
      document.querySelectorAll('.history-view-btn').forEach(button => {
        const active = button.dataset.historyView === historyValueView;
        button.classList.toggle('is-active', active);
        button.setAttribute('aria-pressed', String(active));
      });
      renderHistoryValue();
    }
    function renderPoolHistory(data) {
      historyView.values = Array.isArray(data.values) ? data.values : [];
      renderHistoryWeek();
      const select = document.getElementById('historyValueId'); const selected = select.value;
      select.replaceChildren();
      const groupHosts = new Map();
      (data.values || []).forEach(value => {
        const id = Number(value.id); const groupName = String(value.group || '');
        let host = groupHosts.get(groupName);
        if (!host) {
          host = document.createElement('optgroup'); host.label = groupName;
          groupHosts.set(groupName, host); select.appendChild(host);
        }
        const markers = [];
        if (value.pending_restart === true) markers.push(historyText('pendingRestart', 'Redémarrage requis'));
        const option = document.createElement('option'); option.value = String(id);
        option.textContent = (value.name || ('#' + id)) + markers.map(marker => ' · ' + marker).join('');
        host.appendChild(option);
      });
      if ([...select.options].some(option => option.value === selected)) select.value = selected;
      document.getElementById('historyValueRead').disabled = !select.options.length;
    }
    function cancelHistoryRequest() {
      ++historyView.sequence;
      if (historyView.controller) historyView.controller.abort();
      historyView.controller = null;
    }
    async function loadHistory(valueOnly = false) {
      cancelHistoryRequest();
      const sequence = historyView.sequence;
      const controller = new AbortController(); historyView.controller = controller;
      const timeout = setTimeout(() => controller.abort(), 12000);
      document.getElementById('historyRefresh').disabled = true;
      document.getElementById('historyValueRead').disabled = true;
      const status = document.getElementById('historyStatus');
      status.textContent = historyText('loading', 'Chargement de l’historique…');
      document.getElementById('page-history').setAttribute('aria-busy', 'true');
      try {
        await loadDataValueCatalog().catch(() => {});
        const id = document.getElementById('historyValueId').value;
        const daily = document.getElementById('historyValuePeriod').value;
        const url = valueOnly ? `/api/history/value?id=${encodeURIComponent(id)}&daily=${encodeURIComponent(daily)}` : '/api/history/pool';
        const data = await fetchOkJson(url, { cache: 'no-store', signal: controller.signal }, historyText('error', 'Historique indisponible'));
        if (sequence !== historyView.sequence) return;
        if (!valueOnly) {
          renderPoolHistory(data);
          status.textContent = data.ready ? historyText('updated', 'Données actualisées. Les tirets indiquent une absence de mesure.') : historyText('waiting', 'Historique en attente de données ou d’une heure valide.');
        } else {
          data.daily = daily === '1';
          historyValueData = data;
          renderHistoryValue();
          status.textContent = (data.records || []).length ? historyText('updated', 'Données actualisées. Les tirets indiquent une absence de mesure.') : historyText('empty', 'Aucune période disponible pour cette valeur.');
        }
      } catch (error) {
        if (sequence === historyView.sequence) status.textContent = historyText('error', 'Historique indisponible') + ' · ' + historyText('retry', 'Réessayez avec Actualiser. Les données déjà affichées ne sont pas actualisées.');
      } finally {
        clearTimeout(timeout);
        if (sequence === historyView.sequence) {
          historyView.controller = null;
          document.getElementById('historyRefresh').disabled = false;
          document.getElementById('historyValueRead').disabled = !document.getElementById('historyValueId').options.length;
          document.getElementById('page-history').setAttribute('aria-busy', 'false');
        }
      }
    }
    document.getElementById('historyRefresh')?.addEventListener('click', () => loadHistory(false));
    document.getElementById('historyValueRead')?.addEventListener('click', () => loadHistory(true));
    document.querySelectorAll('.history-view-btn').forEach(button => {
      button.addEventListener('click', () => setHistoryValueView(button.dataset.historyView));
    });
    setHistoryValueView(historyValueView);
    document.getElementById('historyDetailClose')?.addEventListener('click', () => document.getElementById('historyDetailDialog')?.close());
    document.getElementById('historyDetailDialog')?.addEventListener('click', (event) => {
      if (event.target === event.currentTarget) event.currentTarget.close();
    });

    function showPage(pageId, options) {
      if ((pageId === 'page-remote-display' && !remoteDisplayPageUrl) ||
          (isAdminOnlyPage(pageId) && !isAdminSession())) {
        pageId = 'page-dashboard';
      }
      const opts = options || {};
      if (flowCfgLocalApplyBusyDepth > 0 && currentPageId === 'page-control' && pageId !== 'page-control') {
        if (flowCfgStatus) {
          flowCfgStatus.textContent = tr('cfg.apply.waitBeforeLeaving', 'Application en cours : attendez la confirmation avant de quitter la configuration.');
        }
        return;
      }
      const deferredHeavyMs = Math.max(0, Number(opts.deferHeavyMs) || 0);
      const pageToken = ++pageLoadToken;
      currentPageId = pageId;
      if (pageId !== 'page-history') cancelHistoryRequest();
      if (pageId !== 'page-activity-log') {
        cancelActivityLogRefresh();
      }
      if (pageId !== 'page-info') {
        stopInfoPolling();
        if (infoHealthDialog?.open) infoHealthDialog.close();
      }
      pages.forEach((el) => el.classList.toggle('active', el.id === pageId));
      menuItems.forEach((el) => el.classList.toggle('active', el.dataset.page === pageId));
      syncRemoteDisplayPage();
      syncMobileTopbarTitle(pageId);
      if (!logsOverlayOpen) setWsStatusText(tr('terminal.inactive', 'inactif'));
      if (pageId === 'page-history') {
        schedulePageTask(pageId, pageToken, deferredHeavyMs, () => loadHistory(false));
      }
      if (pageId === 'page-activity-log') {
        schedulePageTask(pageId, pageToken, deferredHeavyMs, () => refreshActivityLog(false));
      }
      if (pageId === 'page-dashboard') {
        schedulePageTask(pageId,
                         pageToken,
                         deferredHeavyMs > 0 ? (deferredHeavyMs + 120) : 0,
                         () => onDashboardPageShown(false));
      } else {
        stopPoolMeasuresTimer();
        stopPoolAiPreviewPolling();
      }
      if (pageId === 'page-io-summary') {
        schedulePageTask(pageId, pageToken, deferredHeavyMs, () => onIoSummaryPageShown());
      } else {
        stopIoSummaryTimer();
      }
      if (pageId === 'page-data-values') {
        schedulePageTask(pageId, pageToken, deferredHeavyMs, () => loadDataValuesPage());
      }
      if (pageId === 'page-derived-values') {
        schedulePageTask(pageId, pageToken, deferredHeavyMs, () => onDerivedValuesPageShown());
      }
      if (pageId === 'page-calibration') {
        schedulePageTask(pageId,
                         pageToken,
                         deferredHeavyMs > 0 ? (deferredHeavyMs + 180) : 0,
                         () => onCalibrationPageShown());
      }
      if (pageId === 'page-status') {
        schedulePageTask(pageId, pageToken, deferredHeavyMs, () => refreshFlowStatus(false));
      } else {
        stopFlowStatusLiveTimer();
      }
      if (pageId === 'page-system') {
        schedulePageTask(pageId,
                         pageToken,
                         deferredHeavyMs > 0 ? (deferredHeavyMs + 180) : 0,
                         () => onUpgradePageShown());
      }
      if (pageId === 'page-wifi') {
        schedulePageTask(pageId,
                         pageToken,
                         deferredHeavyMs > 0 ? (deferredHeavyMs + 180) : 0,
                         () => onWifiPageShown());
      }
      if (pageId === 'page-control') {
        schedulePageTask(pageId,
                         pageToken,
                         deferredHeavyMs > 0 ? (deferredHeavyMs + 220) : 0,
                         () => onControlPageShown());
      } else {
        stopFlowCfgRetry();
      }
      if (pageId === 'page-info') {
        schedulePageTask(pageId,
                         pageToken,
                         deferredHeavyMs > 0 ? (deferredHeavyMs + 120) : 0,
                         async () => {
                           await loadWebMeta({ skipDrawerRuntimeRender: true });
                           ensureRemoteMenuIconFontLoaded().catch(() => false);
                           await refreshInfoFlowDomains(true);
                           renderInfoPanel();
                           if (pageToken !== pageLoadToken || !isPageActive('page-info') || !isInfoPageVisible()) return;
                           startInfoPolling();
                         });
      }
      if (pageId !== 'page-system') {
        stopUpgradeStatusPolling();
      }
      if (pageId === 'page-users') {
        schedulePageTask(pageId,
                         pageToken,
                         deferredHeavyMs > 0 ? (deferredHeavyMs + 140) : 0,
                         () => refreshUsersList());
      }
      closeMobileDrawer();
    }

    function resolveInitialPageId() {
      try {
        const params = new URLSearchParams(window.location.search || '');
        let requestedPage = String(params.get('page') || '').trim();
        if (requestedPage === 'page-status' || requestedPage === 'page-pool' || requestedPage === 'page-pool-measures') {
          requestedPage = 'page-dashboard';
        }
        if (requestedPage && pages.some((el) => el.id === requestedPage)) {
          if (!isAdminOnlyPage(requestedPage) || isAdminSession()) {
            return requestedPage;
          }
        }
      } catch (err) {
      }
      const activePage = document.querySelector('.page.active');
      if (activePage && activePage.id && (!isAdminOnlyPage(activePage.id) || isAdminSession())) {
        return activePage.id;
      }
      return 'page-dashboard';
    }

    menuItems.forEach((item) => item.addEventListener('click', () => showPage(item.dataset.page)));

    menuToggles.forEach((btn) => btn.addEventListener('click', () => {
      if (isMobileLayout()) {
        setMobileDrawerOpen(!drawer.classList.contains('mobile-open'));
      } else {
        if (hideMenuSvg) return;
        drawer.classList.toggle('collapsed');
      }
    }));

    overlay.addEventListener('click', closeMobileDrawer);
    window.addEventListener('resize', () => {
      if (!isMobileLayout()) {
        setMobileDrawerOpen(false);
      }
    });

    const term = document.getElementById('term');
    const wsStatus = document.getElementById('wsStatus');
    const logSourceSelect = document.getElementById('logSourceSelect');
    const bootLogDumpBtn = document.getElementById('bootLogDumpBtn');
    const runtimeLogModeBtn = document.getElementById('runtimeLogModeBtn');
    const toggleAutoscrollInput = document.getElementById('toggleAutoscroll');
    const logsOverlay = document.getElementById('logsOverlay');
    const openLogsOverlayBtn = document.getElementById('openLogsOverlay');
    const closeLogsOverlayBtn = document.getElementById('closeLogsOverlay');
    const copyLogsBtn = document.getElementById('copyLogs');
    const exportLogsTxtBtn = document.getElementById('exportLogsTxt');
    const activityLogList = document.getElementById('activityLogList');
    const activityLogStatus = document.getElementById('activityLogStatus');
    const activityRefreshBtn = document.getElementById('activityRefreshBtn');
    const activityPurgeBtn = document.getElementById('activityPurgeBtn');
    const activityPrevBtn = document.getElementById('activityPrevBtn');
    const activityNextBtn = document.getElementById('activityNextBtn');
    const activityRangeText = document.getElementById('activityRangeText');
    const activityFilterBtns = Array.from(document.querySelectorAll('[data-activity-filter]'));
    let autoScrollEnabled = true;
    let logsOverlayOpen = false;
    let logViewMode = 'runtime';
    let bootLogRequestToken = 0;
    let activityFilter = 'all';
    let activityWindowShiftHours = 0;
    let activityRequestToken = 0;
    let activityAbortController = null;
    let activityLoadedEvents = [];
    let activityLoadedStats = null;

    const checkUpdatesBtn = document.getElementById('checkUpdates');
    const localReleaseFileInput = document.getElementById('localReleaseFile');
    const localReleaseSelectBtn = document.getElementById('localReleaseSelect');
    const localReleaseSummary = document.getElementById('localReleaseSummary');
    const cancelUpgradeUiBtn = document.getElementById('cancelUpgradeUi');
    const upgradeTableBody = document.getElementById('upgradeTableBody');
    const upgradeProgressBar = document.getElementById('upgradeProgressBar');
    const upgradePct = document.getElementById('upgradePct');
    const upgradeJourneyLabel = document.getElementById('upgradeJourneyLabel');
    const upgradeProgressHint = document.getElementById('upgradeProgressHint');
    const upgradeStageDetail = document.getElementById('upgradeStageDetail');
    const upgradePhaseIcon = document.getElementById('upgradePhaseIcon');
    const upgradeSteps = document.getElementById('upgradeSteps');
    const upgradeFooterStatus = document.getElementById('upgradeFooterStatus');
    const upgradeSuccessReloadCountdown = document.getElementById('upgradeSuccessReloadCountdown');
    const upgradeProgressPanel = document.getElementById('upgradeProgressPanel');

    const wifiEnabled = document.getElementById('wifiEnabled');
    const wifiSsid = document.getElementById('wifiSsid');
    const wifiSsidList = document.getElementById('wifiSsidList');
    const wifiPass = document.getElementById('wifiPass');
    const toggleWifiPassBtn = document.getElementById('toggleWifiPass');
    const scanWifiBtn = document.getElementById('scanWifi');
    const applyWifiCfgBtn = document.getElementById('applyWifiCfg');
    const wifiConfigStatus = document.getElementById('wifiConfigStatus');
    const rebootDeviceTargetSelect = document.getElementById('rebootDeviceTarget');
    const rebootDeviceActionBtn = document.getElementById('rebootDeviceAction');
    const factoryResetDeviceActionBtn = document.getElementById('factoryResetDeviceAction');
    const systemStatusText = document.getElementById('systemStatusText');
    const infoStatusChip = document.getElementById('infoStatusChip');
    const infoGrid = document.getElementById('infoGrid');
    const infoHealthDialog = document.getElementById('infoHealthDialog');
    const infoHealthOpen = document.getElementById('infoHealthOpen');
    const infoHealthClose = document.getElementById('infoHealthClose');
    const infoHealthStatus = document.getElementById('infoHealthStatus');
    const infoTaskHealth = document.getElementById('infoTaskHealth');
    const infoTaskHealthRows = document.getElementById('infoTaskHealthRows');
    const infoEventBusHealth = document.getElementById('infoEventBusHealth');
    const infoEventBusHealthRows = document.getElementById('infoEventBusHealthRows');
    const infoSystemGrid = document.getElementById('infoSystemGrid');
    const infoWifiGrid = document.getElementById('infoWifiGrid');
    const infoMqttGrid = document.getElementById('infoMqttGrid');
    const infoSystemLoader = document.getElementById('infoSystemLoader');
    const infoWifiLoader = document.getElementById('infoWifiLoader');
    const infoMqttLoader = document.getElementById('infoMqttLoader');
    const flowStatusRefreshBtn = document.getElementById('flowStatusRefresh');
    const flowStatusChip = document.getElementById('flowStatusChip');
    const flowStatusGrid = document.getElementById('flowStatusGrid');
    const flowStatusRaw = document.getElementById('flowStatusRaw');
    const ioSummaryCards = document.getElementById('ioSummaryCards');
    const ioSummaryTables = document.getElementById('ioSummaryTables');
    const poolMeasuresDomains = document.getElementById('poolMeasuresDomains');
    const poolMeasuresGrid = document.getElementById('poolMeasuresGrid');
    const poolConfigSummary = document.getElementById('poolConfigSummary');
    const appHeaderInfo = document.getElementById('appHeaderInfo');
    const poolHeroState = document.getElementById('poolHeroState');
    const dashGauges = document.getElementById('dashGauges');
    const dashEquip = document.getElementById('dashEquip');
    const dashSondes = document.getElementById('dashSondes');
    // Scope the tighter spacing to the Sondes panel only.
    if (dashSondes) {
      const sondesPanel = dashSondes.closest('.dash-panel');
      if (sondesPanel) sondesPanel.classList.add('dash-panel-sondes');
    }
    const dashSecurity = document.getElementById('dashSecurity');
    const dashDisinfection = document.getElementById('dashDisinfection');
    const dashFilWindow = document.getElementById('dashFilWindow');
    const dashFilNow = document.getElementById('dashFilNow');
    const dashFilStart = document.getElementById('dashFilStart');
    const dashFilStop = document.getElementById('dashFilStop');
    const dashFilDur = document.getElementById('dashFilDur');
    const dashModeControl = document.getElementById('dashModeControl');
    const dashModeButtons = dashModeControl ? Array.from(dashModeControl.querySelectorAll('[data-mode]')) : [];
    dashModeButtons.forEach((button) => button.addEventListener('click', () => applyDashboardMode(button.dataset.mode)));
    const poolDisinfectionModes = document.getElementById('poolDisinfectionModes');
    const poolConfigGrid = document.getElementById('poolConfigGrid');
    const poolAiRefreshBtn = document.getElementById('poolAiRefresh');
    const poolAiResultTitle = document.getElementById('poolAiResultTitle');
    const poolAiStatus = document.getElementById('poolAiStatus');
    const poolAiInsightText = document.getElementById('poolAiInsightText');
    const calibrationSensorSelect = document.getElementById('calibrationSensorSelect');
    const calibrationLoadBtn = document.getElementById('calibrationLoadBtn');
    const calibrationComputeBtn = document.getElementById('calibrationComputeBtn');
    const calibrationApplyBtn = document.getElementById('calibrationApplyBtn');
    const calibrationPoint1Measured = document.getElementById('calibrationPoint1Measured');
    const calibrationPoint1Reference = document.getElementById('calibrationPoint1Reference');
    const calibrationPoint1LiveBtn = document.getElementById('calibrationPoint1LiveBtn');
    const calibrationPoint2Measured = document.getElementById('calibrationPoint2Measured');
    const calibrationPoint2Reference = document.getElementById('calibrationPoint2Reference');
    const calibrationPoint2LiveBtn = document.getElementById('calibrationPoint2LiveBtn');
    const calibrationSingleMeasured = document.getElementById('calibrationSingleMeasured');
    const calibrationSingleReference = document.getElementById('calibrationSingleReference');
    const calibrationSingleLiveBtn = document.getElementById('calibrationSingleLiveBtn');
    const calibrationTwoPointFields = document.getElementById('calibrationTwoPointFields');
    const calibrationOnePointFields = document.getElementById('calibrationOnePointFields');
    const calibrationModeHint = document.getElementById('calibrationModeHint');
    const calibrationIoModule = document.getElementById('calibrationIoModule');
    const calibrationC0Current = document.getElementById('calibrationC0Current');
    const calibrationC1Current = document.getElementById('calibrationC1Current');
    const calibrationPreview = document.getElementById('calibrationPreview');
    const calibrationChecks = document.getElementById('calibrationChecks');
    const calibrationStatus = document.getElementById('calibrationStatus');
    const calibrationStatusChip = document.getElementById('calibrationStatusChip');
    const flowCfgRefreshBtn = document.getElementById('flowCfgRefresh');
    const flowCfgResetBtn = document.getElementById('flowCfgReset');
    const flowCfgExportBtn = document.getElementById('flowCfgExport');
    const flowCfgImportBtn = document.getElementById('flowCfgImport');
    const flowCfgImportFileInput = document.getElementById('flowCfgImportFile');
    const flowCfgApplyBtn = document.getElementById('flowCfgApply');
    const flowCfgTree = document.getElementById('flowCfgTree');
    const flowCfgPathLabel = document.getElementById('flowCfgCurrentPath');
    const flowCfgPathMeta = document.getElementById('flowCfgPathMeta');
    const flowCfgFields = document.getElementById('flowCfgFields');
    const flowCfgApplyBusy = document.getElementById('flowCfgApplyBusy');
    const flowCfgStatus = document.getElementById('flowCfgStatus');
    const flowCfgBackupStatus = document.getElementById('flowCfgBackupStatus');
    const flowCfgBackupProgress = document.getElementById('flowCfgBackupProgress');
    const flowCfgBackupProgressLabel = document.getElementById('flowCfgBackupProgressLabel');
    const flowCfgBackupPct = document.getElementById('flowCfgBackupPct');
    const flowCfgBackupProgressBar = document.getElementById('flowCfgBackupProgressBar');
    const flowCfgBackupProgressDot = document.getElementById('flowCfgBackupProgressDot');
    const flowCfgTreePane = flowCfgTree ? flowCfgTree.closest('.cfg-pane') : null;
    const flowCfgDetailPane = flowCfgFields ? flowCfgFields.closest('.cfg-pane') : null;
    let flowCfgCurrentModule = '';
    let flowCfgCurrentData = {};
    let flowCfgCurrentPdmExtension = null;
    let flowCfgPoolSections = [];
    let flowCfgLoadId = 0;
    let flowCfgPoolDeviceOptions = null;
    let flowCfgPoolDeviceOptionsTs = 0;
    let flowCfgPoolDeviceOptionsPromise = null;
    const flowCfgPoolDeviceOptionsTtlMs = 20000;
    let flowCfgChildrenCache = {};
    let flowCfgPath = [];
    let flowCfgExpandedNodes = new Set();
    let flowCfgRootExpanded = true;
    let cfgDocSources = [];
    let flowCfgDocsLoaded = false;
    let flowCfgDocIndex = null;
    let flowCfgDocIndexUnavailable = false;
    const cfgDocWildcardModuleKey = '__wildcard';
    const flowCfgDocModuleCache = new Map();
    const flowCfgDocModuleLoadPromises = new Map();
    let flowCfgDocIndexPromise = null;
    let flowCfgDocI18nLocale = '';
    let flowCfgDocI18nMap = {};
    let flowCfgDocI18nPromise = null;
    let flowCfgTreeLoadingDepth = 0;
    let flowCfgDetailLoadingDepth = 0;
    let flowCfgLoadPromise = null;
    let flowCfgRetryTimer = null;
    let flowCfgFailureStreak = 0;
    let flowCfgLocalApplyBusyDepth = 0;
    let flowCfgApplyBtnSavedText = '';
    let wifiConfigLoadedOnce = false;
    let flowCfgLoadedOnce = false;
    let calibrationLoadedOnce = false;
    let calibrationContext = null;
    let calibrationComputed = null;
    let upgradeManifestState = { manifest: null, manifestUrl: '', baseUrl: '', nextion: null };
    // Shared by automatic page-entry checks and the manual "Vérifier" button.
    // Avoid two simultaneous manifest downloads even on rapid navigation.
    let upgradeCheckPromise = null;
    let upgradePageVisitId = 0;
    let cfgTreeAliases = [];
    let cfgTreeVirtualBranches = [];
    let cfgTreeHiddenBranches = [];
    let cfgTreeNodeTextNames = {};
    let cfgTreeNodeTextNamePending = new Set();
    // Visible nodes only; updates individual labels rather than rebuilding the tree.
    const cfgTreeVisibleNameLabels = new Map();
    const cfgTreeNameMaxConcurrentReads = 3;
    const cfgTreeNameWaiters = [];
    let cfgTreeNameActiveReads = 0;
    let cfgTreeNameGeneration = 0;
    const poolLogicDeviceIoOutputNames = {};
    // Display labels only: these never replace the persisted Nextion/TFT motion IoIds.
    const nextionMotionInputNames = new Map();
    const ioOutputPdmLabels = Object.freeze({
      0: 'Filtration',
      1: 'Pompe pH',
      2: 'Pompe chlore',
      3: 'Robot',
      4: 'Pompe remplissage',
      5: 'Electrolyse',
      6: 'Eclairage',
      7: 'Chauffage eau',
      8: 'COMP01',
      9: 'COMP02',
      10: 'COMP03',
      11: 'COMP04',
      12: 'COMP05',
      13: 'COMP06',
      14: 'COMP07',
      15: 'COMP08'
    });
    let wifiScanAutoRequested = false;
    let flowStatusReqSeq = 0;
    let ioSummaryReqSeq = 0;
    let ioSummaryLoadedOnce = false;
    let ioTopologyCache = null;
    let ioTopologyLoadPromise = null;
    let ioSummaryRefreshPromise = null;
    let ioSummaryCardRenderIndex = 0;
    // Keep table DOM and cell signatures across 10-second runtime updates.
    const ioSummaryTableViews = new Map();
    fieldApplyCheckIcon = iconCheckText();
    const flowCfgBackupFormat = 'flowio-configstore-backup';
    const flowCfgBackupVersion = 2;
    const flowCfgBackupRedactedToken = '__REDACTED__';
    const flowCfgBackupPatchTargetBytes = 1300;
    const flowCfgBackupSinglePatchMaxBytes = 32768; // WebConfigPatchMaxBytes
    let flowCfgBackupBusy = false;
    const flowStatusDomainTtlMs = 20000;
    const calibrationSensorDefs = Object.freeze({
      ph: {
        key: 'ph',
        label: 'pH',
        mode: 'two',
        poollogicKey: 'ph_io_id',
        ioSlot: 1,
        runtimeUiId: 2203,
        recommendedSpan: 1.5,
        warningOffset: 1.0
      },
      orp: {
        key: 'orp',
        label: 'ORP',
        mode: 'two',
        poollogicKey: 'dis_io_id',
        ioSlot: 0,
        runtimeUiId: 2204,
        recommendedSpan: 120,
        warningOffset: 120
      },
      psi: {
        key: 'psi',
        label: 'Pression eau (bar)',
        mode: 'two',
        poollogicKey: 'psi_io_id',
        ioSlot: 2,
        runtimeUiId: 2206,
        recommendedSpan: 0.4,
        warningOffset: 0.6
      },
      water_temp: {
        key: 'water_temp',
        label: 'Température eau',
        mode: 'one',
        poollogicKey: 'wat_temp_io_id',
        ioSlot: 4,
        runtimeUiId: 2201,
        recommendedSpan: 0,
        warningOffset: 2.0
      },
      air_temp: {
        key: 'air_temp',
        label: 'Température air',
        mode: 'one',
        poollogicKey: 'air_temp_io_id',
        ioSlot: 5,
        runtimeUiId: 2202,
        recommendedSpan: 0,
        warningOffset: 2.0
      }
    });
    const flowStatusDomainKeys = ['system', 'wifi', 'mqtt', 'pool', 'i2c'];
    const flowStatusDomainCache = {
      system: { data: null, fetchedAt: 0 },
      wifi: { data: null, fetchedAt: 0 },
      mqtt: { data: null, fetchedAt: 0 },
      pool: { data: null, fetchedAt: 0 },
      i2c: { data: null, fetchedAt: 0 }
    };
    const infoFlowDomainKeys = ['system', 'wifi', 'mqtt'];
    const infoRuntimeDomainEntries = Object.freeze({
      system: Object.freeze([
        Object.freeze({ id: 1301 }),
        Object.freeze({ id: 1302 }),
        Object.freeze({ id: 1303 }),
        Object.freeze({ id: 1801 }),
        Object.freeze({ id: 1802 }),
        Object.freeze({ id: 1803 }),
        Object.freeze({ id: 1804 })
      ]),
      wifi: Object.freeze([
        Object.freeze({ id: 1001 }),
        Object.freeze({ id: 1002 }),
        Object.freeze({ id: 1003 }),
        Object.freeze({ id: 1004 })
      ]),
      mqtt: Object.freeze([
        Object.freeze({ id: 2101 }),
        Object.freeze({ id: 2102 }),
        Object.freeze({ id: 2103 }),
        Object.freeze({ id: 2104 }),
        Object.freeze({ id: 2105 }),
        Object.freeze({ id: 2106 })
      ])
    });
    const infoFlowLoaderNodes = {
      system: infoSystemLoader,
      wifi: infoWifiLoader,
      mqtt: infoMqttLoader
    };
    const infoFlowDomainLoading = {
      system: false,
      wifi: false,
      mqtt: false
    };
    let infoFlowLastAttemptAt = 0;
    let infoFlowLastSuccessAt = 0;
    let infoFlowRefreshPromise = null;
    let infoHealthData = null;
    let infoHealthFetchFailed = false;
    let infoHealthRefreshPromise = null;
    const runtimeMeasureDomainKeys = Object.freeze(['mode', 'equipements', 'sondes', 'alarm']);
    let runtimeManifestDomainCache = null;
    let runtimeManifestDomainLoadPromise = null;
    const poolMeasureDomainState = {
      mode: createRuntimeDomainState(),
      equipements: createRuntimeDomainState(),
      sondes: createRuntimeDomainState(),
      alarm: createRuntimeDomainState()
    };
    let dashboardValueCatalogPromise = null;
    let runtimeActionBusyKey = '';
    let runtimeActionDialog = null;
    let runtimeActionDialogRefresh = null;
    const runtimeActionFeedback = new Map();
    const dashboardDualStateTileViews = new WeakMap();
    const dashboardBooleanCardViews = new WeakMap();
    let selectedMobileMeasureDomain = runtimeMeasureDomainKeys[0];
    let poolDashboardSlotsCache = null;
    let poolDashboardSlotsFetchedAt = 0;
    let poolDashboardSlotsLoadPromise = null;
    let poolDashboardSlotsGeneration = 0;
    let poolConfigLoadedOnce = false;
    let poolConfigReqSeq = 0;
    let poolConfigModulesCache = null;
    let poolAiPreviewLoadedOnce = false;
    let poolAiPreviewReqSeq = 0;
    let poolAiPreviewPollTimer = null;
    let poolAiReady = false;
    const poolConfigModuleDefs = Object.freeze([
      Object.freeze({ module: 'poollogic/modes', titleKey: 'pool.card.modes.title', title: 'Pilotage général', icon: 'tune', noteKey: 'pool.card.modes.note', note: 'Choisir Auto, Manu ou Hiver et le type de désinfection.' }),
      Object.freeze({ module: 'poollogic/filtration', titleKey: 'pool.card.filtration.title', title: 'Filtration', icon: 'waves', noteKey: 'pool.card.filtration.note', note: 'La plage de filtration combine contraintes horaires et température d’eau pour protéger le bassin.' }),
      Object.freeze({ module: 'poollogic/ph', titleKey: 'pool.card.ph.title', title: 'Correction pH', icon: 'science', noteKey: 'pool.card.ph.note', note: 'Choisir Désactivée, pH− ou pH+. La régulation fonctionne uniquement en Auto.' }),
      Object.freeze({ module: 'poollogic/heater', titleKey: 'pool.card.heater.title', title: 'Chauffage', icon: 'thermostat', noteKey: 'pool.card.heater.note', note: 'Le chauffage suit sa consigne seulement quand le mode automatique le permet.' }),
      Object.freeze({ module: 'poollogic/refill', titleKey: 'pool.card.refill.title', title: 'Remplissage', icon: 'water_drop', noteKey: 'pool.card.refill.note', note: 'Le remplissage garde une durée minimale pour éviter les cycles trop courts.' }),
      Object.freeze({ module: 'poollogic/safety', titleKey: 'pool.card.safety.title', title: 'Protections', icon: 'health_and_safety', noteKey: 'pool.card.safety.note', note: 'Seuils de pression, hors gel et bascule hiver utilisés par les automatismes.' }),
      Object.freeze({ module: 'poollogic/regulation', titleKey: 'pool.card.regulation.title', title: 'Régulation', icon: 'speed', noteKey: 'pool.card.regulation.note', note: 'Temporisations communes aux régulateurs pH et désinfection.' }),
      Object.freeze({ module: 'poollogic/robot', titleKey: 'pool.card.robot.title', title: 'Robot', icon: 'smart_toy', noteKey: 'pool.card.robot.note', note: 'Fenêtre de lancement et durée du nettoyage automatique.' })
    ]);
    const poolDisinfectionModeDefs = Object.freeze([
      Object.freeze({
        key: 'chlorine',
        typeValue: 0,
        module: 'poollogic/chlorine',
        titleKey: 'pool.disinfection.chlorine.title',
        title: 'Chlore / Brome',
        icon: 'science',
        accent: 'blue',
        noteKey: 'pool.disinfection.chlorine.note',
        note: 'Régulation liquide pilotée par la mesure ORP et une pompe doseuse.'
      }),
      Object.freeze({
        key: 'swg',
        typeValue: 1,
        module: 'poollogic/swg',
        titleKey: 'pool.disinfection.swg.title',
        title: 'Électrolyse',
        icon: 'bolt',
        accent: 'cyan',
        noteKey: 'pool.disinfection.swg.note',
        note: 'Production au sel, soit sur consigne ORP, soit en continu pendant la filtration.'
      }),
      Object.freeze({
        key: 'o2',
        typeValue: 2,
        module: 'poollogic/o2',
        titleKey: 'pool.disinfection.o2.title',
        title: 'Oxygène actif',
        icon: 'bubble_chart',
        accent: 'green',
        noteKey: 'pool.disinfection.o2.note',
        note: 'Dosage hebdomadaire calculé depuis le volume du bassin, la charge et la température.'
      })
    ]);
    const upgradeReconnectFetchTimeoutMs = 1400;
    const upgradeTargetDefs = {
      flowios3: { manifestKey: 'flowios3', target: 'flowios3', endpoint: '/fwupdate/waveshare', label: 'FlowIOS3', order: 10 },
      waveshare: { manifestKey: 'waveshare', target: 'waveshare', endpoint: '/fwupdate/waveshare', label: 'Waveshare', order: 10 },
      esp32s3: { manifestKey: 'esp32s3', target: 'esp32s3', endpoint: '/fwupdate/waveshare', label: 'ESP32-S3', order: 11 },
      'flowios3-spiffs': { manifestKey: 'flowios3-spiffs', target: 'spiffs', endpoint: '/fwupdate/spiffs', label: 'SPIFFS FlowIOS3', order: 39 },
      'esp32s3-spiffs': { manifestKey: 'esp32s3-spiffs', target: 'spiffs', endpoint: '/fwupdate/spiffs', label: 'SPIFFS ESP32-S3', order: 39 },
      'waveshare-spiffs': { manifestKey: 'waveshare-spiffs', target: 'spiffs', endpoint: '/fwupdate/spiffs', label: 'SPIFFS Waveshare', order: 39 },
      nextion: { manifestKey: 'nextion', target: 'nextion', endpoint: '/fwupdate/nextion', label: 'Nextion', order: 30 },
      spiffs: { manifestKey: 'spiffs', target: 'spiffs', endpoint: '/fwupdate/spiffs', label: 'SPIFFS', order: 40 }
    };
    const upgradeComponentDefs = [
      {
        key: 'flowio',
        title: 'FlowIOS3',
        subtitle: 'Firmware + SPIFFS (OTA A/B)',
        icon: 'layers',
        tone: 'blue'
      },
      {
        key: 'nextion',
        title: 'Nextion',
        subtitle: 'Unknown',
        icon: 'display_settings',
        tone: 'orange'
      },
      {
        key: 'remote-display',
        title: 'Remote Display',
        subtitle: 'ESP32 distant',
        icon: 'devices',
        tone: 'green'
      }
    ];

    const wsProto = location.protocol === 'https:' ? 'wss' : 'ws';
    const logSocketPath = '/wslog';
    const logSourceMeta = {
      local: { cmd: 'src:local', label: 'flow.io', statusBusy: 'occupé (1 terminal max)' },
      flowio: { cmd: 'src:flowio', label: 'flow.io', statusBusy: 'occupé (1 terminal max)' }
    };
    let logSource = 'local';
    let logSocket = null;
    let upgradeUiStatusMuted = false;
    const upgradeStatusPoller = createTimeoutRunner(() => pollUpgradeStatusTick());
    const infoRuntimePoller = createIntervalRunner(() => pollInfoRuntimeTick(), infoRefreshActiveMs);
    const infoLocalPoller = createIntervalRunner(() => pollInfoLocalTick(), infoLocalRefreshMs);
    const upgradeReconnectStageTimer = createTimeoutRunner(() => enterUpgradeReconnectPhase());
    const upgradeReconnectMonitor = createIntervalRunner(() => probeUpgradeReconnect(), 1500);
    const dashboardLiveUpdates = createDashboardLiveUpdates({
      isActive: () => getActivePageId() === 'page-dashboard' && !document.hidden,
      canStream: () => webRuntimeEventsAvailable && typeof EventSource === 'function',
      openSource: () => new EventSource('/api/runtime/events'),
      invalidate: () => invalidatePoolDashboardSlots(),
      refresh: (domains) => refreshDashboardLiveDomains(domains)
    });
    const poolMeasuresPoller = createIntervalRunner(() => {
      if (getActivePageId() !== 'page-dashboard' || document.hidden) return;
      dashboardLiveUpdates.poll();
    }, 10000);
    const ioSummaryPoller = createIntervalRunner(() => {
      if (getActivePageId() !== 'page-io-summary' || document.hidden) return;
      return refreshIoSummary(false);
    }, 10000);
    const wifiScanPoller = createTimeoutRunner(() => refreshWifiScanStatus(false));

    function activeLogSourceMeta() {
      return logSourceMeta[logSource] || logSourceMeta.local;
    }

    function applyLogSourceUi() {
      const localOnly = true;
      if (logSourceSelect) {
        logSourceSelect.hidden = localOnly;
        logSourceSelect.disabled = localOnly;
      }
      if (localOnly && logSource !== 'local') {
        setLogSource('local');
      } else if (logSourceSelect && logSourceSelect.value !== logSource) {
        logSourceSelect.value = logSource;
      }
    }

    function setWsStatusText(status) {
      if (!wsStatus) return;
      const meta = activeLogSourceMeta();
      wsStatus.textContent = meta.label + ' : ' + status;
    }

    const ansiState = { fg: null };
    const ansiFgMap = {
      30: '#94a3b8', 31: '#ef4444', 32: '#22c55e', 33: '#f59e0b',
      34: '#60a5fa', 35: '#f472b6', 36: '#22d3ee', 37: '#e2e8f0',
      90: '#64748b', 91: '#f87171', 92: '#4ade80', 93: '#fbbf24',
      94: '#93c5fd', 95: '#f9a8d4', 96: '#67e8f9', 97: '#f8fafc'
    };
    const ansiRe = /\u001b\[([0-9;]*)m/g;

    function applySgrCodes(rawCodes) {
      const codes = rawCodes === '' ? [0] : rawCodes.split(';').map((v) => parseInt(v, 10)).filter(Number.isFinite);
      for (const code of codes) {
        if (code === 0 || code === 39) {
          ansiState.fg = null;
          continue;
        }
        if (Object.prototype.hasOwnProperty.call(ansiFgMap, code)) {
          ansiState.fg = ansiFgMap[code];
        }
      }
    }

    function decodeAnsiLine(rawLine) {
      let out = '';
      let cursor = 0;
      let lineColor = ansiState.fg;
      rawLine.replace(ansiRe, (full, codes, idx) => {
        out += rawLine.slice(cursor, idx);
        applySgrCodes(codes);
        if (ansiState.fg) lineColor = ansiState.fg;
        cursor = idx + full.length;
        return '';
      });
      out += rawLine.slice(cursor);
      return { text: out, color: lineColor };
    }

    function closeLogSocket() {
      if (!logSocket) return;
      logSocket.onopen = null;
      logSocket.onclose = null;
      logSocket.onerror = null;
      logSocket.onmessage = null;
      try {
        logSocket.close();
      } catch (err) {
        // Ignore close errors on stale sockets.
      }
      logSocket = null;
    }

    function connectLogSocket() {
      if (!logsOverlayOpen || document.hidden || logViewMode !== 'runtime') {
        closeLogSocket();
        setWsStatusText(logViewMode === 'boot' ? 'Mode boot' : tr('terminal.inactive', 'inactif'));
        return;
      }
      closeLogSocket();
      setWsStatusText(tr('terminal.connecting', 'connexion...'));
      const meta = activeLogSourceMeta();
      const socket = new WebSocket(wsProto + '://' + location.host + logSocketPath);
      logSocket = socket;
      socket.onopen = () => {
        if (socket !== logSocket) return;
        setWsStatusText(tr('terminal.connected', 'connecté'));
        try {
          socket.send(meta.cmd);
        } catch (err) {
        }
      };
      socket.onclose = (ev) => {
        if (socket !== logSocket) return;
        logSocket = null;
        const code = ev && Number.isFinite(ev.code) ? ev.code : 0;
        if (code === 1008) {
          setWsStatusText(meta.statusBusy);
        } else {
          const disconnected = tr('terminal.disconnected', 'déconnecté');
          setWsStatusText(code ? (disconnected + ' (' + code + ')') : disconnected);
        }
      };
      socket.onerror = () => {
        if (socket !== logSocket) return;
        setWsStatusText(tr('terminal.error', 'erreur'));
      };
      socket.onmessage = (ev) => {
        if (socket !== logSocket) return;
        appendTerminalLine(String(ev.data || ''), true);
      };
    }

    function appendTerminalLine(raw, decodeAnsi) {
      if (!term) return;
      const parsed = decodeAnsi ? decodeAnsiLine(raw) : { text: raw, color: null };
      const row = document.createElement('div');
      row.className = 'log-line';
      if (parsed.color) row.style.color = parsed.color;
      row.textContent = parsed.text;
      term.appendChild(row);
      while (term.childNodes.length > 1200) term.removeChild(term.firstChild);
      if (autoScrollEnabled) term.scrollTop = term.scrollHeight;
    }

    async function requestBootLogDump() {
      logViewMode = 'boot';
      const requestToken = ++bootLogRequestToken;
      closeLogSocket();
      if (term) term.textContent = '';
      updateLogModeUi();
      const limit = 64;
      let offset = 0;
      let loaded = 0;
      let entries = 0;
      let dropped = 0;
      let state = 'unknown';

      if (bootLogDumpBtn) bootLogDumpBtn.disabled = true;
      setWsStatusText('Boot logs : chargement...');
      try {
        while (true) {
          const response = await fetch('/api/logs/boot?offset=' + encodeURIComponent(offset) + '&limit=' + limit);
          if (requestToken !== bootLogRequestToken || logViewMode !== 'boot' || !logsOverlayOpen) return;
          if (!response.ok) {
            throw new Error('HTTP ' + response.status);
          }
          const page = await response.json();
          if (requestToken !== bootLogRequestToken || logViewMode !== 'boot' || !logsOverlayOpen) return;
          const lines = Array.isArray(page.lines) ? page.lines : [];
          entries = Number(page.entries) || 0;
          dropped = Number(page.dropped) || 0;
          state = String(page.state || 'unknown');

          if (offset === 0) {
            appendTerminalLine(
              '===== BOOT LOGS BEGIN - ' + entries + ' lignes disponibles, dropped=' + dropped + ', state=' + state + ' =====',
              false
            );
          }
          for (const line of lines) {
            appendTerminalLine(String(line || ''), true);
          }

          loaded += Number(page.count) || lines.length;
          setWsStatusText('Boot logs : ' + loaded + '/' + entries + ' lignes affichees, ' + dropped + ' perdues, etat=' + state);

          if (page.complete || page.next == null || Number(page.count) === 0) {
            break;
          }
          offset = Number(page.next);
          if (!Number.isFinite(offset) || offset < 0) {
            break;
          }
          await new Promise((resolve) => setTimeout(resolve, 10));
        }
        appendTerminalLine('===== BOOT LOGS END - ' + loaded + '/' + entries + ' lignes affichees =====', false);
        setWsStatusText('Boot logs : ' + loaded + '/' + entries + ' lignes affichees, ' + dropped + ' perdues, etat=' + state);
      } catch (err) {
        if (requestToken !== bootLogRequestToken || logViewMode !== 'boot' || !logsOverlayOpen) return;
        const msg = 'Impossible de charger les logs de boot : ' + (err && err.message ? err.message : String(err));
        appendTerminalLine(msg, false);
        setWsStatusText(msg);
        console.error(err);
      } finally {
        if (requestToken === bootLogRequestToken && bootLogDumpBtn) bootLogDumpBtn.disabled = false;
      }
    }

    function openLogsOverlay() {
      if (!logsOverlay) return;
      logsOverlay.hidden = false;
      logsOverlay.setAttribute('aria-hidden', 'false');
      logsOverlayOpen = true;
      if (term) term.textContent = '';
      if (logViewMode === 'boot') {
        requestBootLogDump();
        return;
      }
      connectLogSocket();
    }

    function closeLogsOverlay() {
      if (!logsOverlay) return;
      logsOverlayOpen = false;
      ++bootLogRequestToken;
      closeLogSocket();
      logsOverlay.hidden = true;
      logsOverlay.setAttribute('aria-hidden', 'true');
      setWsStatusText(tr('terminal.inactive', 'inactif'));
    }

    function activityEventDate(ev) {
      const epoch = Number(ev && ev.epoch_s) || 0;
      if (epoch > 0) return new Date(epoch * 1000);
      return null;
    }

    function formatActivityTime(date) {
      if (!date) return '--:--:--';
      return date.toLocaleTimeString([], { hour: '2-digit', minute: '2-digit', second: '2-digit' });
    }

    function formatActivityDay(date) {
      if (!date) return 'Date inconnue';
      const dayText = date.toLocaleDateString([], { day: 'numeric', month: 'long', year: 'numeric' });
      const startOfDay = new Date(date.getFullYear(), date.getMonth(), date.getDate()).getTime();
      const now = new Date();
      const startOfToday = new Date(now.getFullYear(), now.getMonth(), now.getDate()).getTime();
      const dayOffset = Math.round((startOfToday - startOfDay) / 86400000);
      if (dayOffset === 0) return 'Aujourd’hui · ' + dayText;
      if (dayOffset === 1) return 'Hier · ' + dayText;
      return dayText;
    }

    function formatActivityActor(ev) {
      if (ev && ev.actor_kind === 'remote') return 'Remote (MQTT)';
      if (ev && String(ev.actor_kind || '') === 'user' && ev.actor) {
        return 'par ' + String(ev.actor);
      }
      return 'Système';
    }

    function formatActivityRelative(date) {
      if (!date) return 'heure non synchronisée';
      const diffSec = Math.max(0, Math.round((Date.now() - date.getTime()) / 1000));
      if (diffSec < 60) return diffSec <= 3 ? 'Maintenant' : ('Il y a ' + diffSec + ' secondes');
      const diffMin = Math.round(diffSec / 60);
      if (diffMin < 60) return 'Il y a ' + diffMin + ' min';
      const diffHour = Math.round(diffMin / 60);
      if (diffHour < 24) return 'Il y a ' + diffHour + ' h';
      const diffDay = Math.round(diffHour / 24);
      return 'Il y a ' + diffDay + ' j';
    }

    function activityMatchesFilter(ev) {
      const date = activityEventDate(ev);
      if (date) {
        const end = Date.now() - (activityWindowShiftHours * 3 * 3600000);
        const start = end - (3 * 3600000);
        const ts = date.getTime();
        if (ts < start || ts > end) return false;
      } else if (activityWindowShiftHours !== 0) {
        return false;
      }
      if (activityFilter === 'all') return true;
      if (activityFilter === 'poollogic') return ev.domain_name === 'poollogic' || ev.domain_name === 'pooldevice';
      if (activityFilter === 'manual') return ev.source_name === 'manual';
      if (activityFilter === 'safety') return ev.domain_name === 'alarm' || ev.source_name === 'safety' || ev.severity_name === 'warning' || ev.severity_name === 'alarm';
      if (activityFilter === 'system') return ev.domain_name === 'system';
      return true;
    }

    function updateActivityRangeText() {
      if (!activityRangeText) return;
      const end = new Date(Date.now() - (activityWindowShiftHours * 3 * 3600000));
      const start = new Date(end.getTime() - (3 * 3600000));
      activityRangeText.textContent =
        start.toLocaleDateString([], { day: 'numeric', month: 'short' }) + ' à ' +
        start.toLocaleTimeString([], { hour: '2-digit', minute: '2-digit' }) + ' - ' +
        end.toLocaleDateString([], { day: 'numeric', month: 'short' }) + ' à ' +
        end.toLocaleTimeString([], { hour: '2-digit', minute: '2-digit' });
    }

    function activityWindowBoundsMs() {
      const end = Date.now() - (activityWindowShiftHours * 3 * 3600000);
      return { start: end - (3 * 3600000), end };
    }

    function cancelActivityLogRefresh() {
      activityRequestToken += 1;
      const controller = activityAbortController;
      activityAbortController = null;
      if (controller) controller.abort();
    }

    function renderActivityLog(events, stats) {
      if (!activityLogList) return;
      activityLogList.innerHTML = '';
      updateActivityRangeText();
      const filtered = (Array.isArray(events) ? events : [])
        .filter(activityMatchesFilter)
        .sort((a, b) => {
          const ae = Number(a.epoch_s) || 0;
          const be = Number(b.epoch_s) || 0;
          if (ae !== be) return be - ae;
          return (Number(b.seq) || 0) - (Number(a.seq) || 0);
        });
      if (!filtered.length) {
        const empty = document.createElement('div');
        empty.className = 'activity-empty';
        empty.textContent = 'Aucune activité pour ce filtre.';
        activityLogList.appendChild(empty);
        if (activityLogStatus) {
          if (stats) {
            activityLogStatus.textContent =
              '0/' + (Number(stats.entries) || 0) +
              ' événement(s), persistés=' + (Number(stats.persisted) || 0);
          } else {
            activityLogStatus.textContent = 'Aucune activité.';
          }
        }
        return;
      }
      let currentDay = '';
      let currentDayEvents = null;
      filtered.forEach((ev) => {
        const date = activityEventDate(ev);
        const day = formatActivityDay(date);
        if (day !== currentDay) {
          currentDay = day;
          const daySection = document.createElement('section');
          daySection.className = 'activity-day';
          const dayNode = document.createElement('div');
          dayNode.className = 'activity-day-title';
          dayNode.textContent = day;
          currentDayEvents = document.createElement('div');
          currentDayEvents.className = 'activity-day-events';
          daySection.appendChild(dayNode);
          daySection.appendChild(currentDayEvents);
          activityLogList.appendChild(daySection);
        }
        const row = document.createElement('article');
        row.className = 'activity-row activity-severity-' + String(ev.severity_name || 'info');
        const time = document.createElement('time');
        time.className = 'activity-row-time';
        time.textContent = formatActivityTime(date);
        if (date) time.dateTime = date.toISOString();
        const rail = document.createElement('div');
        rail.className = 'activity-row-rail';
        const icon = document.createElement('span');
        icon.className = 'ui-msr activity-row-icon';
        icon.setAttribute('aria-hidden', 'true');
        icon.textContent = String(ev.icon || 'history');
        rail.appendChild(icon);
        const main = document.createElement('div');
        main.className = 'activity-row-main';
        const title = document.createElement('div');
        title.className = 'activity-row-title';
        const strong = document.createElement('strong');
        strong.textContent = String(ev.title || 'Activité');
        title.appendChild(strong);
        const meta = document.createElement('div');
        meta.className = 'activity-row-meta';
        meta.textContent = formatActivityRelative(date) + ' · ' + formatActivityActor(ev);
        main.appendChild(title);
        if (ev.detail) {
          const detail = document.createElement('div');
          detail.className = 'activity-row-detail';
          detail.textContent = String(ev.detail);
          main.appendChild(detail);
        }
        main.appendChild(meta);
        row.appendChild(time);
        row.appendChild(rail);
        row.appendChild(main);
        currentDayEvents.appendChild(row);
      });
      activityLogList.querySelectorAll('.activity-day-events').forEach((dayEvents) => {
        const rows = dayEvents.querySelectorAll('.activity-row');
        if (!rows.length) return;
        rows[0].classList.add('is-first');
        rows[rows.length - 1].classList.add('is-last');
      });
      if (activityLogStatus && stats) {
        activityLogStatus.textContent =
          filtered.length + '/' + (Number(stats.entries) || filtered.length) +
          ' événement(s), persistés=' + (Number(stats.persisted) || 0);
      }
    }

    async function refreshActivityLog(showBusy) {
      if (!activityLogList) return;
      if (showBusy && activityLogStatus) activityLogStatus.textContent = 'Chargement du journal...';

      if (activityAbortController) activityAbortController.abort();
      const controller = new AbortController();
      activityAbortController = controller;
      const requestToken = ++activityRequestToken;
      const limit = 32;
      let offset = 0;
      const events = [];
      const seenSequences = new Set();
      let stats = null;
      const windowBounds = activityWindowBoundsMs();

      try {
        while (true) {
          const url =
            '/api/activity/logs?order=desc&offset=' + encodeURIComponent(offset) +
            '&limit=' + limit;
          const response = await fetch(url, { cache: 'no-store', signal: controller.signal });
          if (!response.ok) throw new Error('HTTP ' + response.status);
          const page = await response.json();
          if (requestToken !== activityRequestToken) return;

          stats = page;
          const pageEvents = Array.isArray(page.events) ? page.events : [];
          pageEvents.forEach((event) => {
            const sequence = Number(event && event.seq) || 0;
            if (sequence > 0 && seenSequences.has(sequence)) return;
            if (sequence > 0) seenSequences.add(sequence);
            events.push(event);
          });

          const reachedWindowStart = pageEvents.some((event) => {
            const epoch = Number(event && event.epoch_s) || 0;
            return epoch > 0 && (epoch * 1000) <= windowBounds.start;
          });
          if (reachedWindowStart || page.complete || page.next == null || Number(page.count) === 0) break;

          offset = Number(page.next);
          if (!Number.isFinite(offset) || offset < 0 || events.length >= 768) break;
        }

        if (requestToken !== activityRequestToken) return;
        activityLoadedEvents = events;
        activityLoadedStats = stats;
        renderActivityLog(activityLoadedEvents, activityLoadedStats);
      } catch (err) {
        if (err && err.name === 'AbortError') return;
        throw err;
      } finally {
        if (activityAbortController === controller) {
          activityAbortController = null;
        }
      }
    }

    async function purgeActivityLog() {
      if (!confirm('Confirmer la purge du Journal d’Activité ? Cette action efface l’historique en mémoire et dans le SPIFFS.')) {
        return;
      }
      if (activityPurgeBtn) activityPurgeBtn.disabled = true;
      if (activityLogStatus) activityLogStatus.textContent = 'Purge du journal...';
      try {
        const response = await fetch('/api/activity/purge', { method: 'POST', cache: 'no-store' });
        if (!response.ok) throw new Error('HTTP ' + response.status);
        const payload = await response.json().catch(() => ({}));
        if (payload && payload.ok === false) throw new Error('Purge refusée');
        activityWindowShiftHours = 0;
        await refreshActivityLog(false);
        if (activityLogStatus) activityLogStatus.textContent = 'Journal purgé.';
      } catch (err) {
        if (activityLogStatus) activityLogStatus.textContent = 'Purge impossible: ' + (err && err.message ? err.message : String(err));
      } finally {
        if (activityPurgeBtn) activityPurgeBtn.disabled = false;
      }
    }

    function setLogSource(source) {
      let normalized = String(source || '').trim().toLowerCase();
      if (normalized === 'flowio') {
        normalized = 'local';
      }
      logSource = Object.prototype.hasOwnProperty.call(logSourceMeta, normalized) ? normalized : 'local';
      if (logSourceSelect && logSourceSelect.value !== logSource) {
        logSourceSelect.value = logSource;
      }
      if (logsOverlayOpen) {
        if (logViewMode === 'runtime') {
          if (term) term.textContent = '';
          connectLogSocket();
        }
      } else {
        setWsStatusText(tr('terminal.inactive', 'inactif'));
      }
    }

    function refreshAutoscrollUi() {
      toggleAutoscrollInput.checked = autoScrollEnabled;
      toggleAutoscrollInput.setAttribute('aria-checked', autoScrollEnabled ? 'true' : 'false');
      toggleAutoscrollInput.setAttribute(
        'title',
        autoScrollEnabled ? 'Défilement auto activé' : 'Défilement auto désactivé'
      );
    }

    const iconeOeilOuvert = 'Cacher';
    const iconeOeilBarre = 'Voir';

    function mettreAJourEtatVisibiliteMotDePasse(inputEl, toggleBtn, labelAfficher, labelMasquer) {
      if (!inputEl || !toggleBtn) return;
      const isVisible = inputEl.type === 'text';
      toggleBtn.innerHTML = isVisible ? iconeOeilOuvert : iconeOeilBarre;
      toggleBtn.setAttribute('aria-pressed', isVisible ? 'true' : 'false');
      toggleBtn.setAttribute('aria-label', isVisible ? labelMasquer : labelAfficher);
      toggleBtn.setAttribute('title', isVisible ? 'Mot de passe en clair' : 'Mot de passe masqué');
    }

    function basculerVisibiliteMotDePasse(inputEl, toggleBtn, labelAfficher, labelMasquer) {
      if (!inputEl || !toggleBtn) return;
      const isMasked = inputEl.type === 'password';
      inputEl.type = isMasked ? 'text' : 'password';
      mettreAJourEtatVisibiliteMotDePasse(inputEl, toggleBtn, labelAfficher, labelMasquer);
    }
    if (toggleAutoscrollInput) toggleAutoscrollInput.addEventListener('change', () => {
      autoScrollEnabled = !!toggleAutoscrollInput.checked;
      refreshAutoscrollUi();
      if (autoScrollEnabled && term) term.scrollTop = term.scrollHeight;
    });
    if (logSourceSelect) {
      logSourceSelect.value = 'local';
      logSourceSelect.addEventListener('change', () => {
        setLogSource(logSourceSelect.value);
      });
    }
    if (bootLogDumpBtn) {
      bootLogDumpBtn.addEventListener('click', requestBootLogDump);
    }
    function updateLogModeUi() {
      const runtimeSelected = logViewMode === 'runtime';
      if (runtimeLogModeBtn) {
        runtimeLogModeBtn.classList.toggle('is-selected', runtimeSelected);
        runtimeLogModeBtn.setAttribute('aria-pressed', runtimeSelected ? 'true' : 'false');
      }
      if (bootLogDumpBtn) {
        bootLogDumpBtn.classList.toggle('is-selected', !runtimeSelected);
        bootLogDumpBtn.setAttribute('aria-pressed', runtimeSelected ? 'false' : 'true');
      }
    }
    if (runtimeLogModeBtn) {
      runtimeLogModeBtn.addEventListener('click', () => {
        logViewMode = 'runtime';
        ++bootLogRequestToken;
        if (term) term.textContent = '';
        updateLogModeUi();
        connectLogSocket();
      });
    }
    function getDisplayedLogText() {
      // Read the rendered text without terminal styling.
      return term ? (term.innerText || term.textContent || '') : '';
    }

    async function copyLogText(contents) {
      if (navigator.clipboard && navigator.clipboard.writeText) {
        await navigator.clipboard.writeText(contents);
        return;
      }
      // The Clipboard API is unavailable on the device's local HTTP interface.
      const previousFocus = document.activeElement;
      const input = document.createElement('textarea');
      input.value = contents;
      input.readOnly = true;
      input.tabIndex = -1;
      input.setAttribute('aria-hidden', 'true');
      input.style.position = 'fixed';
      input.style.opacity = '0';
      document.body.appendChild(input);
      try {
        input.focus({ preventScroll: true });
        input.select();
        if (!document.execCommand('copy')) throw new Error('Copie refusée');
      } finally {
        input.remove();
        if (previousFocus) previousFocus.focus({ preventScroll: true });
      }
    }

    if (copyLogsBtn) {
      copyLogsBtn.addEventListener('click', async () => {
        const contents = getDisplayedLogText();
        if (!contents.trim()) {
          setWsStatusText('Aucun log à copier');
          return;
        }
        try {
          await copyLogText(contents);
          setWsStatusText('Logs copiés dans le presse-papiers');
        } catch (err) {
          setWsStatusText('Copie des logs impossible');
        }
      });
    }
    if (exportLogsTxtBtn) {
      exportLogsTxtBtn.addEventListener('click', () => {
        if (!term) return;
        const contents = getDisplayedLogText();
        if (!contents.trim()) {
          setWsStatusText('Aucun log à exporter');
          return;
        }
        const blob = new Blob([contents.replace(/\\r?\\n/g, '\\r\\n') + '\\r\\n'], {
          type: 'text/plain;charset=utf-8'
        });
        const url = URL.createObjectURL(blob);
        const link = document.createElement('a');
        link.href = url;
        link.download = 'flowio-' + logViewMode + '-logs-' +
          new Date().toISOString().replace(/[:.]/g, '-') + '.txt';
        document.body.appendChild(link);
        link.click();
        link.remove();
        setTimeout(() => URL.revokeObjectURL(url), 1000);
      });
    }
    if (openLogsOverlayBtn) {
      openLogsOverlayBtn.addEventListener('click', openLogsOverlay);
    }
    infoHealthOpen?.addEventListener('click', openInfoHealthDialog);
    infoHealthClose?.replaceChildren(buildRuntimeActionIcon('close'));
    infoHealthDialog?.addEventListener('close', () => {
      if (isPageActive('page-info')) infoHealthOpen?.focus();
    });
    if (closeLogsOverlayBtn) {
      closeLogsOverlayBtn.addEventListener('click', closeLogsOverlay);
    }
    if (logsOverlay) {
      logsOverlay.addEventListener('click', (ev) => {
        if (ev.target === logsOverlay) closeLogsOverlay();
      });
    }
    document.addEventListener('keydown', (ev) => {
      if (ev.key === 'Escape' && logsOverlayOpen) closeLogsOverlay();
    });
    if (activityRefreshBtn) {
      activityRefreshBtn.addEventListener('click', () => refreshActivityLog(true).catch((err) => {
        if (activityLogStatus) activityLogStatus.textContent = 'Journal indisponible: ' + (err && err.message ? err.message : String(err));
      }));
    }
    if (activityPurgeBtn) {
      activityPurgeBtn.addEventListener('click', () => {
        purgeActivityLog().catch((err) => {
          if (activityLogStatus) activityLogStatus.textContent = 'Purge impossible: ' + (err && err.message ? err.message : String(err));
        });
      });
    }
    if (activityPrevBtn) {
      activityPrevBtn.addEventListener('click', () => {
        activityWindowShiftHours += 1;
        updateActivityRangeText();
        refreshActivityLog(false).catch(() => {});
      });
    }
    if (activityNextBtn) {
      activityNextBtn.addEventListener('click', () => {
        activityWindowShiftHours = Math.max(0, activityWindowShiftHours - 1);
        updateActivityRangeText();
        refreshActivityLog(false).catch(() => {});
      });
    }
    activityFilterBtns.forEach((btn) => {
      btn.addEventListener('click', () => {
        activityFilter = String(btn.dataset.activityFilter || 'all');
        activityFilterBtns.forEach((el) => el.classList.toggle('is-active', el === btn));
        renderActivityLog(activityLoadedEvents, activityLoadedStats);
      });
    });
    applyLogSourceUi();
    refreshAutoscrollUi();
    logSource = 'local';
    setWsStatusText(tr('terminal.inactive', 'inactif'));
    if (flowCfgApplyBtn) flowCfgApplyBtn.disabled = true;

    function setUpgradeProgress(value) {
      const p = Math.max(0, Math.min(100, Number(value) || 0));
      if (upgradeProgressBar) {
        upgradeProgressBar.style.width = p + '%';
        upgradeProgressBar.classList.toggle('is-complete', p >= 100);
      }
      if (upgradePct) {
        upgradePct.textContent = p + '%';
      }
    }

    function setUpgradeMessage(text) {
      const message = String(text || '').trim() || tr('updates.none', 'Aucune opération en cours.');
      if (upgradeFooterStatus) {
        upgradeFooterStatus.innerHTML = '<span class="sdot"></span>' + message;
      }
    }

    function setUpgradeDetail(text) {
      const detail = String(text || '').trim();
      const current = readUpgradeUiSession();
      if (current) {
        current.detail = detail;
        writeUpgradeUiSession(current);
      }
      setUpgradeMessage(detail);
    }

    function readUpgradeUiSession() {
      const raw = getStorageValue(sessionStorage, upgradeUiSessionStorageKey);
      if (!raw) return null;
      try {
        const parsed = JSON.parse(raw);
        return parsed && typeof parsed === 'object' ? parsed : null;
      } catch (err) {
        return null;
      }
    }

    function writeUpgradeUiSession(session) {
      if (!session || typeof session !== 'object') return;
      setStorageValue(sessionStorage, upgradeUiSessionStorageKey, JSON.stringify(session));
    }

    function clearUpgradeUiSession() {
      stopUpgradeReconnectFlow();
      stopUpgradeSuccessReloadCountdown();
      try {
        sessionStorage.removeItem(upgradeUiSessionStorageKey);
      } catch (err) {
      }
    }

    function upgradeTargetLabel(target) {
      const key = String(target || '').trim().toLowerCase();
      if (key === 'flowios3' || key === 'esp32s3') return 'FlowIOS3';
      if (key === 'waveshare') return 'FlowIOS3';
      if (key === 'spiffs') return 'SPIFFS';
      if (key === 'nextion') return 'Nextion';
      if (key === 'release') return 'Flow.IO';
      return 'Firmware';
    }

    function upgradeUsesReconnect(target) {
      const key = String(target || '').trim().toLowerCase();
      return key === 'flowios3' || key === 'esp32s3' || key === 'waveshare' || key === 'spiffs' || key === 'nextion' || key === 'release';
    }

    function upgradeIsPairedTarget(target) {
      return ['flowios3', 'waveshare', 'esp32s3'].includes(String(target || '').trim().toLowerCase());
    }

    function upgradeIsZipTarget(target) {
      return String(target || '').trim().toLowerCase() === 'release';
    }
    function upgradeHasDetailedStages(target) {
      return upgradeIsPairedTarget(target) || upgradeIsZipTarget(target);
    }

    function upgradeStepDefinitions(target) {
      if (upgradeIsZipTarget(target)) {
        // The browser opens ZIP; each image is staged and SHA-verified in
        // PSRAM BEFORE inactive Flash erase/write/readback.
        return [
          { id: 'zip-0', label: tr('updates.zipStage.prepare', 'Préparation du ZIP') },
          { id: 'zip-1', label: tr('updates.zipStage.manifest', 'Lecture du manifeste ZIP') },
          { id: 'zip-2', label: tr('updates.zipStage.receiveSpiffs', 'Réception SPIFFS en PSRAM') },
          { id: 'zip-3', label: tr('updates.zipStage.verifyRamSpiffs', 'SHA-256 SPIFFS en PSRAM') },
          { id: 'zip-4', label: tr('updates.zipStage.prepareSpiffs', 'Préparation Flash SPIFFS') },
          { id: 'zip-5', label: tr('updates.zipStage.writeSpiffs', 'Écriture SPIFFS en Flash') },
          { id: 'zip-6', label: tr('updates.zipStage.verifySpiffs', 'Relecture et SHA-256 SPIFFS en Flash') },
          { id: 'zip-7', label: tr('updates.zipStage.receiveFirmware', 'Réception firmware en PSRAM') },
          { id: 'zip-8', label: tr('updates.zipStage.verifyRamFirmware', 'SHA-256 firmware en PSRAM') },
          { id: 'zip-9', label: tr('updates.zipStage.prepareFirmware', 'Préparation Flash firmware') },
          { id: 'zip-10', label: tr('updates.zipStage.writeFirmware', 'Écriture firmware en Flash') },
          { id: 'zip-11', label: tr('updates.zipStage.verifyFirmware', 'Relecture et SHA-256 firmware en Flash') },
          { id: 'zip-12', label: tr('updates.zipStage.activate', 'Activation des partitions A/B') },
          { id: 'zip-13', label: tr('updates.zipStage.reboot', 'Redémarrage Flow.IO') },
          { id: 'zip-14', label: tr('updates.zipStage.reconnect', 'Reconnexion et validation') }
        ];
      }
      if (upgradeIsPairedTarget(target)) {
        // PSRAM OTA downloads and flash writes are distinct, independently
        // measured phases for each image. The low-memory streaming fallback
        // correctly identifies simultaneous receive+write instead.
        return [
          { id: 'ota-0', label: tr('updates.otaStage.init', 'Initialisation') },
          { id: 'ota-1', label: tr('updates.otaStage.manifest', 'Lecture du manifeste') },
          { id: 'ota-2', label: tr('updates.otaStage.downloadSpiffs', 'Téléchargement SPIFFS en PSRAM') },
          { id: 'ota-3', label: tr('updates.otaStage.verifyRamSpiffs', 'SHA-256 SPIFFS en mémoire') },
          { id: 'ota-4', label: tr('updates.otaStage.prepareSpiffs', 'Préparation de la partition SPIFFS') },
          { id: 'ota-5', label: tr('updates.otaStage.writeSpiffs', 'Écriture du SPIFFS en flash') },
          { id: 'ota-6', label: tr('updates.otaStage.verifySpiffs', 'Vérification SPIFFS en flash') },
          { id: 'ota-7', label: tr('updates.otaStage.downloadFirmware', 'Téléchargement firmware en PSRAM') },
          { id: 'ota-8', label: tr('updates.otaStage.verifyRamFirmware', 'SHA-256 firmware en mémoire') },
          { id: 'ota-9', label: tr('updates.otaStage.prepareFirmware', 'Préparation de la partition firmware') },
          { id: 'ota-10', label: tr('updates.otaStage.writeFirmware', 'Écriture du firmware en flash') },
          { id: 'ota-11', label: tr('updates.otaStage.verifyFirmware', 'Vérification firmware en flash') },
          { id: 'ota-12', label: tr('updates.otaStage.activate', 'Activation des partitions A/B') },
          { id: 'ota-13', label: tr('updates.otaStage.reboot', 'Redémarrage') },
          { id: 'ota-14', label: tr('updates.otaStage.reconnect', 'Reconnexion') }
        ];
      }
      return [
        { id: 'target', label: tr('updates.step.target', 'Initialisation') },
        { id: 'download', label: tr('updates.step.download', 'Connexion') },
        { id: 'flash', label: tr('updates.step.flash', 'Mise à jour') },
        { id: 'reboot', label: tr('updates.step.reboot', 'Redémarrage') },
        { id: 'reconnect', label: tr('updates.step.reconnect', 'Reconnexion') }
      ];
    }

    function upgradePairedOtaStageIndex(session) {
      const isZip = String(session && session.target || '').trim().toLowerCase() === 'release';
      if (!isZip && !upgradeIsPairedTarget(session && session.target)) return null;
      const phase = String(session && session.phase || 'idle');
      const stage = String(session && session.otaBackendStage || '').trim().toLowerCase();
      const msg = String(session && session.backendMessage || '').trim().toLowerCase();
      if (phase === 'target') return 0;
      if (phase === 'reboot') return 13;
      if (phase === 'reconnect' || phase === 'done') return 14;
      if (isZip) {
        const zipStages = {
          zip_prepare: 0, zip_manifest: 1,
          zip_spiffs_receive: 2, zip_spiffs_ram_verify: 3,
          zip_spiffs_prepare: 4, zip_spiffs_flash: 5,
          zip_spiffs_readback: 6, zip_spiffs_verified: 6,
          zip_firmware_receive: 7, zip_firmware_ram_verify: 8,
          zip_firmware_prepare: 9, zip_firmware_flash: 10,
          zip_firmware_readback: 11, zip_firmware_verified: 11,
          zip_activate: 12
        };
        if (Object.prototype.hasOwnProperty.call(zipStages, stage)) return zipStages[stage];
        return phase === 'download' || phase === 'flash' ? 1 : null;
      }
      // Prefer the explicit firmware stage, not the generic HTTPClient state:
      // an image may download and then flash in the same paired OTA operation.
      const stages = {
        manifest: 1,
        spiffs_download: 2,
        spiffs_ram_verify: 3,
        spiffs_prepare: 4,
        spiffs_write: 5,
        spiffs_stream: 5,
        spiffs_verify: 6,
        firmware_download: 7,
        firmware_ram_verify: 8,
        firmware_prepare: 9,
        firmware_write: 10,
        firmware_stream: 10,
        firmware_verify: 11,
        activate: 12
      };
      if (Object.prototype.hasOwnProperty.call(stages, stage)) return stages[stage];
      if (phase === 'download') return 1;
      if (phase !== 'flash') return null;
      // Compatibility with older paired firmware that sends only text.
      if (msg.includes('downloading filesystem to psram')) return 2;
      if (msg.includes('sha-256 filesystem in psram')) return 3;
      if (msg.includes('preparing release filesystem')) return 4;
      if (msg.includes('writing release filesystem')) return 5;
      if (msg.includes('verifying release filesystem')) return 6;
      if (msg.includes('filesystem sha-256 ok')) return 7;
      if (msg.includes('downloading firmware to psram')) return 7;
      if (msg.includes('sha-256 firmware in psram')) return 8;
      if (msg.includes('preparing release firmware')) return 9;
      if (msg.includes('writing release firmware')) return 10;
      if (msg.includes('verifying release firmware')) return 11;
      if (msg.includes('firmware sha-256 ok') || msg.includes('activating paired release')) return 12;
      return null;
    }

    function upgradePairedPhaseDetail(target, phase, stage, stageProgress, msg) {
      const session = { target: target, phase: phase, otaBackendStage: stage, backendMessage: msg };
      const index = upgradePairedOtaStageIndex(session);
      const defs = upgradeStepDefinitions(target);
      if (index === null || !defs[index]) return tr('updates.otaStage.generic', 'Transfert OTA en cours');
      const label = defs[index].label;
      const progressKeys = ['spiffs_download', 'spiffs_write', 'spiffs_stream',
        'firmware_download', 'firmware_write', 'firmware_stream',
        'zip_spiffs_receive', 'zip_spiffs_flash', 'zip_spiffs_readback',
        'zip_firmware_receive', 'zip_firmware_flash', 'zip_firmware_readback'];
      const text = progressKeys.includes(stage)
        ? label + ' · ' + Math.max(0, Math.min(100, Number(stageProgress) || 0)) + '%'
        : label;
      if (stage === 'spiffs_stream' || stage === 'firmware_stream') {
        return text + ' · ' + tr('updates.otaStage.streaming', 'Réception et écriture simultanées');
      }
      return text;
    }

    function upgradePairedOtaStageText(session) {
      if (!upgradeHasDetailedStages(session && session.target)) return '';
      const phase = String(session && session.phase || 'idle');
      if (phase === 'idle' || phase === 'error') return '';
      const index = upgradePairedOtaStageIndex(session);
      if (index === null) return tr('updates.otaStage.generic', 'Transfert OTA en cours');
      const defs = upgradeStepDefinitions(session.target);
      const prefix = tr('updates.stepCounter', 'Étape {current} sur {total}')
        .replace('{current}', String(index + 1))
        .replace('{total}', String(defs.length));
      const label = defs[index].label;
      // The global percentage is already shown at the right of the progress bar.
      return prefix + ' · ' + label;
    }

    function upgradePhaseIndex(phase) {
      if (phase === 'target') return 0;
      if (phase === 'download') return 1;
      if (phase === 'flash') return 2;
      if (phase === 'reboot') return 3;
      if (phase === 'reconnect') return 4;
      if (phase === 'done') return 5;
      return -1;
    }

    function upgradePhaseTitle(session) {
      const phase = String(session && session.phase ? session.phase : 'idle');
      if (phase === 'target') return tr('updates.title.target', 'Préparation de la mise à jour');
      if (upgradeHasDetailedStages(session && session.target) &&
          (phase === 'download' || phase === 'flash')) {
        const index = upgradePairedOtaStageIndex(session);
        const stages = upgradeStepDefinitions(session.target);
        if (index !== null && stages[index]) return stages[index].label;
      }
      if (phase === 'download') return tr('updates.title.download', 'Téléchargement de la mise à jour');
      if (phase === 'flash') {
        const paired = upgradeIsPairedTarget(session && session.target);
        return paired ? tr('updates.title.paired', 'Mise à jour du firmware et du SPIFFS')
          : tr('updates.title.flash', 'Mise à jour du firmware');
      }
      if (phase === 'reboot') return tr('updates.title.reboot', 'Redémarrage de l’appareil');
      if (phase === 'reconnect') return tr('updates.title.reconnect', 'Reconnexion de l’appareil');
      if (phase === 'done') return tr('updates.title.done', 'Mise à jour terminée');
      if (phase === 'error') return tr('updates.title.error', 'Échec de la mise à jour');
      return tr('updates.progress', 'Statut de l’upgrade');
    }

    function upgradeProgressHintText(session, targetLabel) {
      const phase = String(session && session.phase ? session.phase : 'idle');
      if (upgradeHasDetailedStages(session && session.target)) {
        if (phase === 'flash' || phase === 'reboot') return tr('updates.hint.flash', 'Ne coupez pas l’alimentation.');
        if (phase === 'reconnect') return tr('updates.hint.reconnect', 'Cette page se rafraîchit automatiquement.');
        return '';
      }
      if (phase === 'flash') return tr('updates.hint.flash', 'Ne coupez pas l’alimentation.');
      if (phase === 'reconnect') return tr('updates.hint.reconnect', 'Cette page se rafraîchit automatiquement.');
      const index = upgradePhaseIndex(phase);
      if (index < 0) return '';
      const total = upgradeStepDefinitions(session && session.target).length;
      const counter = tr('updates.stepCounter', 'Étape {current} sur {total}')
        .replace('{current}', String(Math.min(index + 1, total)))
        .replace('{total}', String(total));
      return targetLabel ? counter + ' · ' + targetLabel : counter;
    }

    function nextionOtaPhaseDetail(stage, progress, fallback) {
      const pct = Math.max(0, Math.min(100, Number(progress) || 0));
      const suffix = ' (' + pct + '%)';
      switch (String(stage || '').toLowerCase()) {
        case 'nextion_download':
          return tr('updates.nextion.phase.download', 'Téléchargement du fichier Nextion en PSRAM') + suffix;
        case 'nextion_verify':
          return tr('updates.nextion.phase.verify', 'Vérification du firmware en PSRAM') + suffix;
        case 'nextion_uart':
          return tr('updates.nextion.phase.uart', 'Initialisation de la liaison série Nextion');
        case 'nextion_upload':
          return tr('updates.nextion.phase.upload', 'Transfert UART vers le Nextion') + suffix;
        case 'nextion_ack':
          return tr('updates.nextion.phase.ack', 'Attente de confirmation du Nextion');
        default:
          return fallback;
      }
    }

    function upgradePhasePercent(session) {
      const phase = String(session && session.phase ? session.phase : 'idle');
      const progress = Math.max(0, Math.min(100, Number(session && session.backendProgress) || 0));
      const reconnectProgress = Math.max(0, Math.min(100, Number(session && session.reconnectProgress) || 0));
      if (phase === 'target') {
        // Nextion has not yet downloaded any bytes.
        return String(session && session.target || '').toLowerCase() === 'nextion' ? 0 : 1;
      }
      // Nextion progress is derived from real PSRAM/UART byte counts.
      // Never synthesize the old 5% "flashing" minimum.
      if (String(session && session.target || '').toLowerCase() === 'nextion' &&
          (phase === 'download' || phase === 'flash')) {
        return Math.max(0, Math.min(96, progress));
      }
      if (upgradeHasDetailedStages(session && session.target) &&
          (phase === 'download' || phase === 'flash')) {
        const index = upgradePairedOtaStageIndex(session);
        if (index !== null) {
          // Overall bar follows completed stages while the active download
          // or flash-write phase advances by its OWN byte percentage.
          const key = String(session && session.otaBackendStage || '');
          const moving = ['spiffs_download', 'spiffs_write', 'spiffs_stream',
            'firmware_download', 'firmware_write', 'firmware_stream',
            'zip_spiffs_receive', 'zip_spiffs_flash', 'zip_spiffs_readback',
            'zip_firmware_receive', 'zip_firmware_flash', 'zip_firmware_readback'].includes(key);
          const phaseProgress = moving
            ? Math.max(0, Math.min(100, Number(session.otaBackendStepProgress) || 0)) / 100
            : 0;
          return Math.max(2, Math.min(95, Math.round(2 + (Math.max(0, index - 1) +
            phaseProgress) * 93 / 12)));
        }
      }
      if (phase === 'download') return 1 + Math.round(progress * 0.04);
      if (phase === 'flash') return 5 + Math.round(progress * 0.90);
      if (phase === 'reboot') return 97;
      if (phase === 'reconnect') return 97 + Math.round(reconnectProgress * 0.03);
      if (phase === 'done') return 100;
      if (phase === 'error') {
        // Do not invent a 6%-or-12% minimum when Nextion failed before data
        // transfer. Preserve the last real reported progress instead.
        if (String(session && session.target || '').toLowerCase() === 'nextion') {
          return Math.max(0, Math.min(100, Number(session && session.lastPercent) || 0));
        }
        return Math.max(6, Math.min(96, Number(session && session.lastPercent) || 12));
      }
      return 0;
    }

    function upgradeStepProgress(stepId, state, session) {
      if (state === 'done') return 100;
      // Paired OTA dots display the image-local HTTP / flash percentage.
      if (String(stepId || '').startsWith('ota-') ||
          String(stepId || '').startsWith('zip-')) {
        if (state !== 'active') return null;
        const stage = String(session && session.otaBackendStage || '');
        if (['spiffs_download', 'spiffs_write', 'spiffs_stream',
             'firmware_download', 'firmware_write', 'firmware_stream',
             'zip_spiffs_receive', 'zip_spiffs_flash', 'zip_spiffs_readback',
             'zip_firmware_receive', 'zip_firmware_flash', 'zip_firmware_readback'].includes(stage)) {
          return Math.max(0, Math.min(100, Number(session.otaBackendStepProgress) || 0));
        }
        return null;
      }
      if (state !== 'active') return null;
      const phase = String(session && session.phase ? session.phase : '');
      if (String(session && session.target || '').toLowerCase() === 'nextion' &&
          (phase === 'download' || phase === 'flash')) {
        return Math.max(0, Math.min(100, Number(session && session.otaBackendStepProgress) || 0));
      }
      if (stepId !== phase) return null;
      if (phase === 'target') return 100;
      if (phase === 'download' || phase === 'flash') {
        return Math.max(0, Math.min(100, Number(session && session.backendProgress) || 0));
      }
      if (phase === 'reboot') return 100;
      if (phase === 'reconnect') {
        return Math.max(0, Math.min(100, Number(session && session.reconnectProgress) || 0));
      }
      if (phase === 'done') return 100;
      return null;
    }

    function upgradeStepStatusLabel(stepId, state, session) {
      if (state === 'done') return tr('updates.step.status.done', 'Terminé');
      const progress = upgradeStepProgress(stepId, state, session);
      if (state === 'active') {
        return progress !== null
          ? tr('updates.step.status.inProgressPct', 'En cours ({pct}%)').replace('{pct}', String(progress))
          : tr('updates.step.status.inProgress', 'En cours');
      }
      if (state === 'pending') return tr('updates.step.status.pending', 'En attente');
      if (state === 'error') return tr('updates.step.status.error', 'Erreur');
      return tr('updates.step.status.pending', 'En attente');
    }

    function upgradeStepState(stepId, session) {
      const phase = String(session && session.phase ? session.phase : 'idle');
      if ((String(stepId || '').startsWith('ota-') ||
           String(stepId || '').startsWith('zip-')) &&
          upgradeHasDetailedStages(session && session.target)) {
        if (phase === 'idle') return 'pending';
        if (phase === 'done') return 'done';
        const stepIndex = Number(stepId.slice(4));
        const currentIndex = Number(session && session.otaStageIndex);
        if (!Number.isInteger(currentIndex) || currentIndex < 0) return 'pending';
        if (stepIndex < currentIndex) return 'done';
        if (stepIndex === currentIndex) return phase === 'error' ? 'error' : 'active';
        return 'pending';
      }
      if (phase === 'idle') return 'pending';
      if (phase === 'error') {
        const failedStep = String(session && session.failedStep ? session.failedStep : 'flash');
        const failedIndex = upgradePhaseIndex(failedStep);
        const stepIndex = upgradePhaseIndex(stepId);
        if (stepIndex < failedIndex) return 'done';
        if (stepId === failedStep) return 'error';
        return 'pending';
      }
      const activeIndex = upgradePhaseIndex(phase);
      const stepIndex = upgradePhaseIndex(stepId);
      if (stepIndex < activeIndex) return 'done';
      if (stepIndex === activeIndex) return phase === 'done' ? 'done' : 'active';
      return 'pending';
    }

    function renderUpgradeSteps(session) {
      if (!upgradeSteps) return;
      const defs = upgradeStepDefinitions(session && session.target);
      upgradeSteps.innerHTML = '';
      defs.forEach((step) => {
        const state = upgradeStepState(step.id, session);
        const dot = document.createElement('span');
        dot.className = 'upd-step ' + state;
        dot.setAttribute('role', 'listitem');
        dot.setAttribute('title', step.label);
        dot.setAttribute('aria-label', step.label + ' — ' + upgradeStepStatusLabel(step.id, state, session));
        if (state === 'active') {
          const activeDot = document.createElement('span');
          activeDot.className = 'upd-step-active-dot';
          activeDot.setAttribute('aria-hidden', 'true');
          dot.appendChild(activeDot);
        } else if (state === 'done' || state === 'error') {
          const glyph = document.createElement('span');
          glyph.className = 'upd-step-check' + (disableWebIcons ? '' : ' ui-msr');
          glyph.setAttribute('aria-hidden', 'true');
          glyph.textContent = disableWebIcons
            ? (state === 'done' ? iconCheckText() : '!')
            : (state === 'done' ? 'check' : 'close');
          dot.appendChild(glyph);
        }
        upgradeSteps.appendChild(dot);
      });
    }

    function isUpgradeUiCancelable(session) {
      const phase = String(session && session.phase ? session.phase : 'idle');
      return !!(session && (session.awaitingReconnect || phase === 'target' || phase === 'download' || phase === 'flash' || phase === 'reboot' || phase === 'reconnect' || phase === 'error'));
    }

    function syncUpgradeCancelButton(session) {
      if (!cancelUpgradeUiBtn) return;
      const canCancel = isUpgradeUiCancelable(session);
      cancelUpgradeUiBtn.hidden = !canCancel;
      cancelUpgradeUiBtn.disabled = !canCancel;
      const phase = String(session && session.phase ? session.phase : 'idle');
      const label = phase === 'error'
        ? tr('updates.dismiss', 'Fermer')
        : tr('updates.cancel', 'Annuler');
      cancelUpgradeUiBtn.setAttribute('aria-label', label);
      cancelUpgradeUiBtn.setAttribute('title', label);
    }

    function renderUpgradeJourney(session) {
      const safeSession = session && typeof session === 'object' ? session : { phase: 'idle', target: '' };
      const phase = String(safeSession.phase || 'idle');
      const detail = String(safeSession.detail || '');
      const targetLabel = upgradeTargetLabel(safeSession.target);
      const phaseTitle = upgradePhaseTitle(safeSession);
      if (upgradeStageDetail) {
        const stageText = upgradePairedOtaStageText(safeSession);
        upgradeStageDetail.textContent = stageText;
        upgradeStageDetail.hidden = !stageText;
      }
      if (upgradeProgressPanel) {
        upgradeProgressPanel.classList.toggle('is-paired', upgradeHasDetailedStages(safeSession.target));
        const progressVisible = phase === 'target' || phase === 'download' || phase === 'flash'
          || phase === 'reboot' || phase === 'reconnect' || phase === 'error';
        upgradeProgressPanel.hidden = !progressVisible;
        upgradeProgressPanel.classList.toggle('is-error', phase === 'error');
      }
      if (upgradeJourneyLabel) {
        upgradeJourneyLabel.textContent = phaseTitle;
      }
      if (upgradeProgressHint) {
        const hint = upgradeProgressHintText(safeSession, targetLabel);
        upgradeProgressHint.textContent = hint;
        upgradeProgressHint.hidden = !hint;
      }
      if (upgradePhaseIcon) {
        const glyph = upgradePhaseIcon.querySelector('.ui-msr');
        if (glyph) glyph.textContent = phase === 'error' ? 'error' : 'sync';
        upgradePhaseIcon.classList.toggle('is-error', phase === 'error');
      }
      setUpgradeProgress(Math.max(upgradePhasePercent(safeSession),
        Math.max(0, Math.min(100, Number(safeSession.lastPercent) || 0))));
      setUpgradeMessage(detail || (phase === 'idle' ? tr('updates.none', 'Aucune opération en cours.') : phaseTitle));
      renderUpgradeSteps(safeSession);
      syncUpgradeCancelButton(safeSession);
    }

    function updateUpgradeUiSession(patch) {
      const current = readUpgradeUiSession() || {
        phase: 'idle',
        target: '',
        detail: tr('updates.none', 'Aucune opération en cours.'),
        backendProgress: 0,
        lastPercent: 0,
        awaitingReconnect: false,
        reconnectShown: false,
        reconnectProgress: 0,
        operationId: 0,
        bootId: 0
      };
      const next = Object.assign({}, current, patch || {});
      const stageIndex = upgradePairedOtaStageIndex(next);
      if (stageIndex !== null) {
        const previousIndex = Number(next.otaStageIndex);
        next.otaStageIndex = Math.max(Number.isInteger(previousIndex) ? previousIndex : 0, stageIndex);
      }
      // A 200-response retry may restart one download at byte zero.
      // Keep the overall stage bar monotonic; show the real restarted
      // percentage beside the active stage instead.
      next.lastPercent = Math.max(Number(next.lastPercent) || 0, upgradePhasePercent(next));
      writeUpgradeUiSession(next);
      renderUpgradeJourney(next);
      return next;
    }

    function startUpgradeUiSession(target) {
      stopUpgradeReconnectFlow();
      stopUpgradeSuccessReloadCountdown();
      upgradeUiStatusMuted = false;
      return updateUpgradeUiSession({
        phase: 'target',
        target: target,
        detail: tr('updates.detail.targetSelected', 'Sélection de la cible {target}.')
          .replace('{target}', upgradeTargetLabel(target)),
        backendProgress: 0,
        awaitingReconnect: false,
        reconnectShown: false,
        reconnectProgress: 0,
        operationId: 0,
        bootId: 0,
        backendMessage: '',
        otaBackendStage: '',
        otaBackendStepProgress: 0,
        otaStageIndex: 0,
        lastPercent: 0,
        failedStep: ''
      });
    }

    function cancelUpgradeUiSession() {
      stopUpgradeSuccessReloadCountdown();
      upgradeUiStatusMuted = true;
      stopUpgradeStatusPolling();
      clearUpgradeUiSession();
      renderUpgradeJourney({
        phase: 'idle',
        target: '',
        detail: tr('updates.none', 'Aucune opération en cours.')
      });
    }

    function stopUpgradeReconnectFlow() {
      upgradeReconnectStageTimer.stop();
      upgradeReconnectMonitor.stop();
    }

    function scheduleUpgradeReconnectPhase(delayMs) {
      upgradeReconnectStageTimer.schedule(Math.max(0, Number(delayMs) || 0));
    }

    function startUpgradeReconnectMonitor() {
      upgradeReconnectMonitor.start();
    }

    function markUpgradeUiAwaitingReconnect() {
      const current = readUpgradeUiSession();
      if (!current || !current.awaitingReconnect) return null;
      return updateUpgradeUiSession({
        phase: 'reconnect',
        detail: tr('updates.detail.awaitReconnect', 'Attente de Reconnection.'),
        reconnectShown: true,
        reconnectProgress: Math.max(5, Math.min(95, Number(current.reconnectProgress) || 0))
      });
    }

    function stopUpgradeSuccessReloadCountdown() {
      if (upgradeSuccessReloadCountdownTimer !== null) {
        clearTimeout(upgradeSuccessReloadCountdownTimer);
        upgradeSuccessReloadCountdownTimer = null;
      }
      if (upgradeSuccessReloadCountdown) {
        upgradeSuccessReloadCountdown.textContent = '';
        upgradeSuccessReloadCountdown.hidden = true;
      }
    }

    function scheduleUpgradeReloadAfterSuccess(operationId, target) {
      // Trigger only after the matching successful OTA receipt is observed
      // after reconnect; a pre-reboot "done" status is not sufficient.
      if (!upgradeUsesReconnect(target)) return false;
      const id = Number(operationId);
      if (!Number.isSafeInteger(id) || id <= 0) return false;
      const token = String(target || '').trim().toLowerCase() + ':' + String(id);
      try {
        // Persist the reload token BEFORE starting the countdown so repeated
        // polls and the new page cannot cause repeated auto-reloads.
        if (sessionStorage.getItem(upgradeSuccessReloadStorageKey) === token) return false;
        sessionStorage.setItem(upgradeSuccessReloadStorageKey, token);
      } catch (err) {
        // Without storage, prefer no automatic reload over a reload loop.
        return false;
      }

      stopUpgradeSuccessReloadCountdown();
      let secondsRemaining = 3;
      const tick = () => {
        const latest = readUpgradeUiSession();
        // Cancel if a subsequent OTA started, failed or was dismissed.
        if (!latest || latest.phase !== 'done' || Number(latest.operationId) !== id) {
          stopUpgradeSuccessReloadCountdown();
          return;
        }
        if (secondsRemaining === 0) {
          stopUpgradeSuccessReloadCountdown();
          window.location.reload();
          return;
        }
        if (upgradeSuccessReloadCountdown) {
          upgradeSuccessReloadCountdown.textContent = tr(
            'updates.reloadCountdown',
            'Rechargement de la page dans {seconds} s…'
          ).replace('{seconds}', String(secondsRemaining));
          upgradeSuccessReloadCountdown.hidden = false;
        }
        secondsRemaining -= 1;
        upgradeSuccessReloadCountdownTimer = setTimeout(tick, 1000);
      };
      tick();
      return true;
    }

    function markUpgradeUiCompletedAfterReceipt(target) {
      const current = readUpgradeUiSession();
      if (!current) return null;
      stopUpgradeReconnectFlow();
      return updateUpgradeUiSession({
        phase: 'done',
        target: target || current.target,
        detail: tr('updates.detail.done', 'Mise à jour terminée.'),
        backendProgress: 100,
        awaitingReconnect: false,
        reconnectShown: true,
        reconnectProgress: 100,
        failedStep: ''
      });
    }

    function incrementUpgradeReconnectProgress() {
      const current = readUpgradeUiSession();
      if (!current || !current.awaitingReconnect) return null;
      const nextProgress = Math.max(5, Math.min(95, (Number(current.reconnectProgress) || 0) + 12));
      return updateUpgradeUiSession({
        phase: 'reconnect',
        detail: tr('updates.detail.awaitReconnect', 'Attente de Reconnection.'),
        reconnectShown: true,
        reconnectProgress: nextProgress
      });
    }

    function enterUpgradeReconnectPhase() {
      const current = readUpgradeUiSession();
      if (!current || !current.awaitingReconnect) return null;
      markUpgradeUiAwaitingReconnect();
      startUpgradeReconnectMonitor();
      return readUpgradeUiSession();
    }

    async function fetchUpgradeReconnectHeartbeat() {
      const supportsAbort = typeof AbortController === 'function';
      const controller = supportsAbort ? new AbortController() : null;
      const timeoutId = controller
        ? setTimeout(() => {
            try {
              controller.abort();
            } catch (err) {
            }
          }, upgradeReconnectFetchTimeoutMs)
        : null;
      try {
        return await fetchOkJson('/api/fwupdate/status', {
          cache: 'no-store',
          signal: controller ? controller.signal : undefined
        }, 'état de mise à jour indisponible');
      } finally {
        if (timeoutId) clearTimeout(timeoutId);
      }
    }

    async function probeUpgradeReconnect() {
      const current = readUpgradeUiSession();
      if (!current || !current.awaitingReconnect) {
        stopUpgradeReconnectFlow();
        return;
      }
      try {
        updateUpgradeView(await fetchUpgradeReconnectHeartbeat());
      } catch (err) {
        incrementUpgradeReconnectProgress();
      }
    }

    function resumeUpgradeReconnectFlow() {
      const current = readUpgradeUiSession();
      if (!current || !current.awaitingReconnect) return;
      if (current.reconnectShown || current.phase === 'reconnect') {
        startUpgradeReconnectMonitor();
        return;
      }
      scheduleUpgradeReconnectPhase(700);
    }

    function localReleaseOverallProgress(current, target, progress) {
      const filesystemTotal = Number(current && current.releaseFilesystemTotal) || 0;
      const firmwareTotal = Number(current && current.releaseFirmwareTotal) || 0;
      const total = filesystemTotal + firmwareTotal;
      const percent = Math.max(0, Math.min(100, Number(progress) || 0));
      if (total <= 0) return percent;
      if (String(target || '').trim().toLowerCase() === 'spiffs') {
        return Math.round((percent / 100) * filesystemTotal / total * 100);
      }
      return Math.round((filesystemTotal + (percent / 100) * firmwareTotal) / total * 100);
    }

    function updateUpgradeView(data) {
      if (!data || data.ok !== true) return;
      const current = readUpgradeUiSession();
      const state = String(data.state || 'idle');
      const target = String(data.target || (current && current.target) || '').trim().toLowerCase();
      const progress = Math.max(0, Math.min(100, Number(data.progress) || 0));
      const msg = String(data.msg || '').trim();
      const otaBackendStage = String(data.ota_stage || '').trim().toLowerCase();
      const otaBackendStepProgress = Math.max(0, Math.min(100,
        Number(data.ota_stage_progress) || 0));
      const operationId = Number(data.operation_id) > 0 ? Number(data.operation_id) : 0;
      const bootId = Number(data.boot_id) > 0 ? Number(data.boot_id) : 0;
      const currentOperationId = Number(current && current.operationId) > 0
        ? Number(current.operationId)
        : 0;
      const receipt = data.last_operation && typeof data.last_operation === 'object'
        ? data.last_operation
        : null;
      const receiptOperationId = Number(receipt && receipt.operation_id) > 0
        ? Number(receipt.operation_id)
        : 0;
      const receiptMatches = currentOperationId > 0 && receiptOperationId === currentOperationId;
      const receiptResult = receiptMatches ? String(receipt.result || '') : '';

      if (receiptResult === 'succeeded') {
        // Do not turn the ZIP's 15-step journey into remote OTA steps during
        // post-reboot receipt confirmation.
        const completedTarget = upgradeIsZipTarget(current && current.target)
          ? 'release' : String(receipt.target || target);
        markUpgradeUiCompletedAfterReceipt(completedTarget);
        scheduleUpgradeReloadAfterSuccess(currentOperationId, completedTarget);
        return;
      }
      if (receiptResult === 'failed' || receiptResult === 'interrupted') {
        stopUpgradeReconnectFlow();
        updateUpgradeUiSession({
          phase: 'error',
          target: upgradeIsZipTarget(current && current.target)
            ? 'release' : String(receipt.target || target),
          detail: receiptResult === 'interrupted'
            ? tr('updates.err.interrupted', 'La mise à jour a été interrompue avant sa finalisation.')
            : normalizeUpgradeHttpErrorMessage(msg, tr('updates.err.updateGeneric', 'Erreur de mise à jour.')),
          backendProgress: progress,
          awaitingReconnect: false,
          reconnectShown: false,
          reconnectProgress: 0,
          failedStep: current && current.phase && current.phase !== 'idle' ? current.phase : 'flash',
          bootId: bootId
        });
        return;
      }

      if (currentOperationId > 0 && operationId > 0 && operationId !== currentOperationId) {
        return;
      }

      if (upgradeUiStatusMuted) {
        if (state !== 'idle' && state !== 'done' && state !== 'error') return;
        upgradeUiStatusMuted = false;
      }

      const isLocalRelease = String(current && current.target || '').trim().toLowerCase() === 'release';
      if (isLocalRelease && !(current && current.awaitingReconnect)
          && (state === 'queued' || state === 'downloading' || state === 'flashing' || state === 'done')) {
        stopUpgradeReconnectFlow();
        updateUpgradeUiSession({
          phase: state === 'queued' ? (current.phase || 'target')
            : state === 'downloading' ? 'download' : 'flash',
          target: 'release',
          // ZIP backend progress is now global (Flash-committed byte count),
          // not a per-image percentage to weight a second time.
          backendProgress: Math.max(Number(current.backendProgress) || 0, progress),
          otaBackendStage: current.otaBackendStage ||
            (otaBackendStage.startsWith('zip_') ? otaBackendStage : ''),
          otaBackendStepProgress: Number(current.otaBackendStepProgress) || 0,
          awaitingReconnect: false,
          reconnectShown: false,
          reconnectProgress: 0,
          operationId: operationId || currentOperationId,
          bootId: bootId,
          failedStep: ''
        });
        return;
      }
      if (isLocalRelease && state === 'rebooting') {
        if (current.awaitingReconnect) return;
        updateUpgradeUiSession({
          phase: 'reboot',
          target: 'release',
          otaBackendStage: 'zip_activate',
          otaBackendStepProgress: 100,
          detail: tr('updates.zipStage.reboot', 'Redémarrage Flow.IO'),
          backendProgress: 100,
          awaitingReconnect: true,
          reconnectShown: false,
          reconnectProgress: 0,
          operationId: operationId || currentOperationId,
          bootId: bootId
        });
        scheduleUpgradeReconnectPhase(900);
        return;
      }

      if (state === 'idle') {
        if (currentOperationId > 0 && current && current.phase !== 'done' && current.phase !== 'error') {
          stopUpgradeReconnectFlow();
          updateUpgradeUiSession({
            phase: 'error',
            detail: tr('updates.err.resultUnavailable', 'Le résultat de la mise à jour n’est pas disponible après reconnexion.'),
            awaitingReconnect: false,
            reconnectShown: false,
            reconnectProgress: 0,
            failedStep: current.phase || 'reconnect',
            bootId: bootId
          });
        } else if (!current || current.phase === 'idle') {
          clearUpgradeUiSession();
          renderUpgradeJourney({ phase: 'idle', target: '', detail: tr('updates.none', 'Aucune opération en cours.') });
        }
        return;
      }

      if (state === 'queued') {
        stopUpgradeReconnectFlow();
        updateUpgradeUiSession({
          phase: 'target',
          target: target,
          backendMessage: msg,
          otaBackendStage: '',
          otaBackendStepProgress: 0,
          detail: tr('updates.detail.targetSelected', 'Sélection de la cible {target}.')
            .replace('{target}', upgradeTargetLabel(target)),
          backendProgress: progress,
          awaitingReconnect: false,
          reconnectShown: false,
          reconnectProgress: 0,
          operationId: operationId || currentOperationId,
          bootId: bootId,
          failedStep: ''
        });
        return;
      }

      if (state === 'downloading') {
        stopUpgradeReconnectFlow();
        updateUpgradeUiSession({
          phase: 'download',
          target: target,
          backendMessage: msg,
          otaBackendStage: otaBackendStage,
          otaBackendStepProgress: otaBackendStepProgress,
          detail: target === 'nextion'
            ? nextionOtaPhaseDetail(otaBackendStage, otaBackendStepProgress,
                                   tr('updates.title.download', 'Téléchargement de la mise à jour'))
            : upgradeIsPairedTarget(target)
              ? upgradePairedPhaseDetail(target, 'download', otaBackendStage,
                                         otaBackendStepProgress, msg)
              : 'Connexion au serveur.',
          backendProgress: progress,
          awaitingReconnect: false,
          reconnectShown: false,
          reconnectProgress: 0,
          operationId: operationId || currentOperationId,
          bootId: bootId,
          failedStep: ''
        });
        return;
      }

      if (state === 'flashing') {
        stopUpgradeReconnectFlow();
        updateUpgradeUiSession({
          phase: 'flash',
          target: target,
          backendMessage: msg,
          otaBackendStage: otaBackendStage,
          otaBackendStepProgress: otaBackendStepProgress,
          detail: target === 'nextion'
            ? nextionOtaPhaseDetail(otaBackendStage, otaBackendStepProgress,
                                   tr('updates.title.flash', 'Mise à jour du firmware'))
            : upgradeIsPairedTarget(target)
              ? upgradePairedPhaseDetail(target, 'flash', otaBackendStage,
                                         otaBackendStepProgress, msg)
              : 'Mise à jour en cours.',
          backendProgress: progress,
          awaitingReconnect: false,
          reconnectShown: false,
          reconnectProgress: 0,
          operationId: operationId || currentOperationId,
          bootId: bootId,
          failedStep: ''
        });
        return;
      }

      if (state === 'rebooting') {
        stopUpgradeReconnectFlow();
        updateUpgradeUiSession({
          phase: 'reboot',
          target: target,
          backendMessage: msg,
          detail: 'Redémarrage.',
          backendProgress: 100,
          awaitingReconnect: true,
          reconnectShown: false,
          reconnectProgress: 0,
          operationId: operationId || currentOperationId,
          bootId: bootId,
          failedStep: ''
        });
        scheduleUpgradeReconnectPhase(900);
        return;
      }

      if (state === 'done') {
        if (upgradeUsesReconnect(target)) {
          stopUpgradeReconnectFlow();
          updateUpgradeUiSession({
            phase: 'reboot',
            target: target,
            detail: tr('updates.phase.reboot', 'Redémarrage') + '.',
            backendProgress: 100,
            awaitingReconnect: true,
            reconnectShown: false,
            reconnectProgress: 0,
            operationId: operationId || currentOperationId,
            bootId: bootId,
            failedStep: ''
          });
          scheduleUpgradeReconnectPhase(900);
        } else {
          stopUpgradeReconnectFlow();
          updateUpgradeUiSession({
            phase: 'done',
            target: target,
            detail: tr('updates.detail.done', 'Mise à jour terminée.'),
            backendProgress: 100,
            awaitingReconnect: false,
            reconnectShown: true,
            reconnectProgress: 100,
            operationId: operationId || currentOperationId,
            bootId: bootId,
            failedStep: ''
          });
        }
        return;
      }

      if (state === 'error') {
        stopUpgradeReconnectFlow();
        updateUpgradeUiSession({
          phase: 'error',
          target: target,
          detail: normalizeUpgradeHttpErrorMessage(msg, tr('updates.err.updateGeneric', 'Erreur de mise à jour.')),
          backendProgress: progress,
          awaitingReconnect: false,
          reconnectShown: false,
          reconnectProgress: 0,
          operationId: operationId || currentOperationId,
          bootId: bootId,
          failedStep: current && current.phase && current.phase !== 'idle' ? current.phase : 'flash'
        });
      }
    }

    function normalizeFirmwareVersionForCompare(value) {
      // Early Remote Display builds accidentally included C++ string-literal
      // quotes inside the announced firmware version (e.g. ""0.7.2"+date).
      // Strip only surrounding quote characters; preserve the real version.
      return String(value || '').trim().split('+')[0]
        .replace(/^["']+|["']+$/g, '').replace(/^v/i, '');
    }

    function compareFirmwareVersions(a, b) {
      const left = normalizeFirmwareVersionForCompare(a).split(/[.-]/).map((part) => Number.parseInt(part, 10));
      const right = normalizeFirmwareVersionForCompare(b).split(/[.-]/).map((part) => Number.parseInt(part, 10));
      const len = Math.max(left.length, right.length);
      for (let i = 0; i < len; ++i) {
        const av = Number.isFinite(left[i]) ? left[i] : 0;
        const bv = Number.isFinite(right[i]) ? right[i] : 0;
        if (av > bv) return 1;
        if (av < bv) return -1;
      }
      return 0;
    }

    function manifestArtifactList(manifest, key) {
      if (!manifest || typeof manifest !== 'object') return [];
      const artifacts = (manifest.artifacts && typeof manifest.artifacts === 'object') ? manifest.artifacts : manifest;
      const artifact = artifacts[key];
      if (Array.isArray(artifact)) {
        return artifact.filter((entry) => entry && typeof entry === 'object');
      }
      if (artifact && typeof artifact === 'object' && Array.isArray(artifact.versions)) {
        return artifact.versions
          .filter((entry) => entry && typeof entry === 'object')
          .map((entry) => Object.assign({}, artifact, entry, { versions: undefined }));
      }
      if (artifact && typeof artifact === 'object' && (artifact.version || artifact.path || artifact.url)) {
        return [artifact];
      }
      if (artifact && typeof artifact === 'object') {
        return Object.keys(artifact)
          .map((version) => {
            const entry = artifact[version];
            return entry && typeof entry === 'object' ? Object.assign({ version: version }, entry) : null;
          })
          .filter(Boolean);
      }
      return [];
    }

    function manifestBaseUrl(manifestUrl) {
      const url = String(manifestUrl || '').trim();
      const idx = url.lastIndexOf('/');
      return idx >= 0 ? url.slice(0, idx + 1) : '';
    }

    function joinManifestArtifactUrl(baseUrl, artifact) {
      if (!artifact || typeof artifact !== 'object') return '';
      const raw = String(artifact.url || artifact.path || '').trim();
      if (!raw) return '';
      if (/^https?:\/\//i.test(raw)) return raw;
      return String(baseUrl || '') + raw.replace(/^\/+/, '');
    }

    function formatManifestBuildDate(artifact) {
      if (!artifact || typeof artifact !== 'object') return '';
      return String(artifact.build_date || artifact.built_at || artifact.date || '').trim();
    }

    function endpointForUpgradeTarget(target) {
      const key = String(target || '').trim().toLowerCase();
      if (key === 'flowios3' || key === 'esp32s3') return '/fwupdate/waveshare';
      if (key === 'waveshare') return '/fwupdate/waveshare';
      if (key === 'spiffs') return '/fwupdate/spiffs';
      if (key === 'nextion') return '/fwupdate/nextion';
      return '';
    }

    function manifestTargetDef(key) {
      return upgradeTargetDefs[String(key || '').trim().toLowerCase()] || null;
    }

    function manifestCategoryVisibleForProfile(category) {
      const key = String(category || '').trim().toLowerCase();
      if (!key) return false;
      // Do not expose the distant ESP32 artifact unless that very ESP32 is
      // paired online and its source IP has passed the UDP Hello checks.
      if (key === 'remote-display') return remoteDisplayReady();
      if (isWaveshareProfile()) {
        return key === 'flowios3' || key === 'esp32s3' || key === 'waveshare'
          || key === 'nextion';
      }
      if (isFlowIOProfile()) {
        return key === 'flowio';
      }
      return true;
    }

    function resolveArtifactTarget(category, artifact) {
      const explicit = String(artifact && (artifact.target || artifact.update_target) ? (artifact.target || artifact.update_target) : '').trim().toLowerCase();
      if (explicit) return explicit;
      const def = manifestTargetDef(category);
      return def && def.target ? def.target : String(category || '').trim().toLowerCase();
    }

    function resolveArtifactEndpoint(category, artifact, target) {
      const categoryKey = String(category || '').trim().toLowerCase();
      if (categoryKey === 'flowios3' || categoryKey === 'esp32s3' || categoryKey === 'waveshare') {
        return '/fwupdate/waveshare';
      }
      const explicit = String(artifact && (artifact.route || artifact.endpoint || artifact.update_route) ? (artifact.route || artifact.endpoint || artifact.update_route) : '').trim();
      if (explicit) {
        if (/^\/fwupdate\//.test(explicit)) return explicit;
        if (/^fwupdate\//.test(explicit)) return '/' + explicit;
        return endpointForUpgradeTarget(explicit);
      }
      const def = manifestTargetDef(category);
      return def && def.endpoint ? def.endpoint : endpointForUpgradeTarget(target);
    }

    function formatManifestArtifactTitle(category, artifact) {
      const def = manifestTargetDef(category);
      const title = String(artifact && (artifact.title || artifact.name) ? (artifact.title || artifact.name) : '').trim();
      if (title) return title;
      const label = String(artifact && artifact.label ? artifact.label : '').trim();
      if (label) return label;
      return def && def.label ? def.label : String(category || 'Firmware');
    }

    function manifestArtifactEntries(manifest, manifestUrl) {
      if (!manifest || typeof manifest !== 'object') return [];
      const baseUrl = manifestBaseUrl(manifestUrl);
      const artifacts = (manifest.artifacts && typeof manifest.artifacts === 'object') ? manifest.artifacts : manifest;
      return Object.keys(artifacts)
        .reduce((entries, category) => {
          if (!manifestCategoryVisibleForProfile(category)) return entries;
          const def = manifestTargetDef(category);
          const orderBase = def && Number.isFinite(def.order) ? def.order : 1000;
          manifestArtifactList(manifest, category)
            .filter((artifact) => joinManifestArtifactUrl(baseUrl, artifact))
            .sort((a, b) => compareFirmwareVersions(String(b.version || ''), String(a.version || '')))
            .forEach((artifact, index) => {
              const target = resolveArtifactTarget(category, artifact);
              entries.push({
                category: category,
                artifact: artifact,
                title: formatManifestArtifactTitle(category, artifact),
                version: String(artifact.version || '').trim() || 'version inconnue',
                buildDate: formatManifestBuildDate(artifact) || '-',
                notes: String(artifact.notes || artifact.release_notes || '').trim() || 'Notes de version indisponibles.',
                url: joinManifestArtifactUrl(baseUrl, artifact),
                target: target,
                endpoint: resolveArtifactEndpoint(category, artifact, target),
                order: orderBase + index / 100
              });
            });
          return entries;
        }, [])
        .sort((a, b) => {
          if (a.order !== b.order) return a.order - b.order;
          return compareFirmwareVersions(String(b.version || ''), String(a.version || ''));
        });
    }

    function setUpgradeCardsEmpty(text) {
      renderUpgradeCatalog();
      if (text) setUpgradeMessage(text);
    }

    function setUpgradeCardsError(detail) {
      renderUpgradeCatalog({ error: detail || tr('updates.err.checkGeneric', 'Échec de la vérification.') });
    }

    function splitUpgradeVersionStamp(rawVersion, fallbackBuildDate) {
      const raw = String(rawVersion || '').trim();
      const plusIndex = raw.indexOf('+');
      // Legacy Remote Display 0.7.2 advertises a double-quoted C++ version
      // instead of plain 0.7.2. Otherwise the guarded migration rejects it
      // as an unknown peer before downloading the first firmware byte.
      const main = (plusIndex >= 0 ? raw.slice(0, plusIndex) : raw)
        .trim().replace(/^["']+|["']+$/g, '');
      const plusBuild = plusIndex >= 0 ? raw.slice(plusIndex + 1).trim() : '';
      return {
        version: main || '-',
        build: formatUpgradeBuildStamp(plusBuild || fallbackBuildDate || '')
      };
    }

    function formatUpgradeBuildStamp(rawValue) {
      const raw = String(rawValue || '').trim();
      if (!raw || raw === '-') return '-';
      const compact = raw.match(/^(\d{4})(\d{2})(\d{2})[._-]?(\d{2})(\d{2})(\d{2})$/);
      if (compact) {
        return compact[3] + '/' + compact[2] + '/' + compact[1] + ' ' + compact[4] + ':' + compact[5] + ':' + compact[6];
      }
      const parsed = Date.parse(raw);
      if (Number.isFinite(parsed)) {
        const d = new Date(parsed);
        return d.toLocaleDateString(currentWebLocaleTag()) + ' ' + d.toLocaleTimeString(currentWebLocaleTag(), {
          hour: '2-digit',
          minute: '2-digit',
          second: '2-digit'
        });
      }
      return raw;
    }

    function upgradeBuildStampValue(rawValue) {
      const raw = String(rawValue || '').trim();
      if (!raw || raw === '-') return 0;
      const compact = raw.match(/^(\d{4})(\d{2})(\d{2})[._-]?(\d{2})(\d{2})(\d{2})$/);
      if (compact) {
        return Number(compact[1] + compact[2] + compact[3] + compact[4] + compact[5] + compact[6]);
      }
      const parsed = Date.parse(raw);
      return Number.isFinite(parsed) ? parsed : 0;
    }

    function compareUpgradeArtifacts(a, b) {
      const versionCompare = compareFirmwareVersions(String(a && a.version ? a.version : ''), String(b && b.version ? b.version : ''));
      if (versionCompare !== 0) return versionCompare;
      const aStamp = splitUpgradeVersionStamp(a && a.version, formatManifestBuildDate(a)).build;
      const bStamp = splitUpgradeVersionStamp(b && b.version, formatManifestBuildDate(b)).build;
      const dateCompare = upgradeBuildStampValue(aStamp) - upgradeBuildStampValue(bStamp);
      if (dateCompare > 0) return 1;
      if (dateCompare < 0) return -1;
      return 0;
    }

    function buildUpgradeEntry(category, artifact, baseUrl) {
      const target = resolveArtifactTarget(category, artifact);
      const split = splitUpgradeVersionStamp(artifact.version, formatManifestBuildDate(artifact));
      return {
        category: category,
        artifact: artifact,
        title: formatManifestArtifactTitle(category, artifact),
        version: split.version,
        buildDate: split.build,
        url: joinManifestArtifactUrl(baseUrl, artifact),
        target: target,
        endpoint: resolveArtifactEndpoint(category, artifact, target)
      };
    }

    function upgradeManifestKeysForComponent(componentKey) {
      const key = String(componentKey || '').trim().toLowerCase();
      if (key === 'flowio') {
        return ['flowios3', 'waveshare', 'esp32s3'];
      }
      if (key === 'spiffs') {
        return ['spiffs', 'flowios3-spiffs', 'esp32s3-spiffs', 'waveshare-spiffs'];
      }
      return [key];
    }

    function latestUpgradeEntryForComponent(componentKey, manifest, manifestUrl) {
      if (!manifest || typeof manifest !== 'object') return null;
      const baseUrl = manifestBaseUrl(manifestUrl);
      const entries = [];
      const nextionSelection = componentKey === 'nextion' && upgradeManifestState
        && upgradeManifestState.nextion && typeof upgradeManifestState.nextion === 'object'
        ? upgradeManifestState.nextion
        : null;
      const selectedNextionPath = nextionSelection && nextionSelection.artifact_selected === true
        ? String(nextionSelection.artifact_path || '').trim()
        : '';
      upgradeManifestKeysForComponent(componentKey).forEach((category) => {
        manifestArtifactList(manifest, category)
          .filter((artifact) => joinManifestArtifactUrl(baseUrl, artifact))
          .filter((artifact) => componentKey !== 'nextion'
            || (!!selectedNextionPath && String(artifact.path || '').trim() === selectedNextionPath))
          .forEach((artifact) => {
            entries.push(buildUpgradeEntry(category, artifact, baseUrl));
          });
      });
      if (!entries.length) return null;
      entries.sort((a, b) => compareUpgradeArtifacts(b.artifact, a.artifact));
      return entries[0];
    }

    function nextionRecoveryEntries(manifest, manifestUrl) {
      if (!manifest || typeof manifest !== 'object') return [];
      const baseUrl = manifestBaseUrl(manifestUrl);
      const latestByCompatibility = new Map();
      manifestArtifactList(manifest, 'nextion')
        .filter((artifact) => ['NX4832K035_011', 'NX8048P050_011', 'NX8048P070_011']
          .includes(String(artifact.display_compatibility || '').trim()))
        .filter((artifact) => joinManifestArtifactUrl(baseUrl, artifact))
        .forEach((artifact) => {
          const entry = buildUpgradeEntry('nextion', artifact, baseUrl);
          if (entry.target !== 'nextion' || entry.endpoint !== '/fwupdate/nextion') return;
          entry.compatibility = String(artifact.display_compatibility || '').trim();
          entry.recovery = true;
          const previous = latestByCompatibility.get(entry.compatibility);
          if (!previous || compareUpgradeArtifacts(entry.artifact, previous.artifact) > 0) {
            latestByCompatibility.set(entry.compatibility, entry);
          }
        });
      return Array.from(latestByCompatibility.values())
        .sort((left, right) => left.compatibility.localeCompare(right.compatibility));
    }

    function formatDetectedNextionVersion(rawValue) {
      const raw = String(rawValue || '').trim();
      if (!raw || raw === '0') return '-';
      if (raw.indexOf('.') >= 0) return raw;
      const n = Number.parseInt(raw, 10);
      if (!Number.isFinite(n) || n <= 0) return raw;
      if (n >= 100) {
        return Math.floor(n / 100) + '.' + (Math.floor(n / 10) % 10) + '.' + (n % 10);
      }
      return raw;
    }

    function currentUpgradeVersionForComponent(componentKey) {
      const key = String(componentKey || '').trim().toLowerCase();
      if (key === 'nextion') {
        return splitUpgradeVersionStamp(formatDetectedNextionVersion(nextionDisplayVersion), '');
      }
      if (key === 'remote-display') {
        return splitUpgradeVersionStamp(remoteNextionFirmwareVersion || '-', '');
      }
      const localFw = String(localFirmwareVersion || '').trim();
      const flow = String(window.__flowIoFirmwareVersion || '').trim();
      const firmware = localFw && localFw !== '-' ? localFw : flow;
      return splitUpgradeVersionStamp(firmware && firmware !== '-' ? firmware : '-', '');
    }

    // The remote ESP32 has its OWN HTTP server. Do not send its binary to
    // Flow.io's /fwupdate/* endpoints or attempt a cross-origin XHR upload.
    // The remote portal performs the OTA via same-origin POST on its own IP.
    function remoteDisplayOtaUrl(ip) {
      const raw = String(ip || '').trim();
      if (!/^(?:[0-9]{1,3}\.){3}[0-9]{1,3}$/.test(raw)) return '';
      const parts = raw.split('.').map((part) => Number(part));
      if (parts.some((n, i) => !Number.isInteger(n) || n > 255 || String(n) !== raw.split('.')[i])
          || parts[0] === 0 || parts[0] === 127 || parts[0] >= 224) return '';
      return 'http://' + parts.join('.') + '/';
    }

    function remoteDisplayReady() {
      return remoteNextionEnabled && remoteNextionConnected &&
        !!remoteDisplayOtaUrl(remoteNextionIp);
    }

    // Use the existing Flow.io metadata/reachability probe, never poll the remote HTTP server.
    function syncRemoteDisplayPage(data) {
      if (data) {
        remoteDisplayPageUrl = data.remote_nextion_enabled === true &&
          data.remote_nextion_connected === true ? remoteDisplayOtaUrl(data.remote_nextion_ip) : '';
      }
      const menu = document.querySelector('[data-page="page-remote-display"]');
      const frame = document.getElementById('remoteDisplayFrame');
      const available = isAdminSession() && !!remoteDisplayPageUrl;
      if (menu) menu.hidden = !available;
      if (!available && getActivePageId() === 'page-remote-display') {
        showPage('page-dashboard');
      }
      if (!frame) return;
      if (available && getActivePageId() === 'page-remote-display') {
        if (frame.getAttribute('src') !== remoteDisplayPageUrl) {
          frame.setAttribute('src', remoteDisplayPageUrl);
        }
      } else if (frame.hasAttribute('src')) {
        frame.removeAttribute('src');
      }
    }

    function verifiedRemoteFirmwareEntry(manifest, manifestUrl) {
      const entry = latestUpgradeEntryForComponent('remote-display', manifest, manifestUrl);
      if (!entry || !entry.artifact || !entry.url || !manifestUrl) return null;
      const artifact = entry.artifact;
      const name = 'FlowIO_RemoteDisplay_ESP32-' + entry.version + '.bin';
      const size = Number(artifact.size);
      const digest = String(artifact.sha256 || '').trim().toLowerCase();
      if (!/^FlowIO_RemoteDisplay_ESP32-\d+\.\d+\.\d+\.bin$/.test(name) ||
          artifact.path !== name || artifact.target !== 'remote-display' ||
          artifact.kind !== 'esp32-firmware' ||
          artifact.route !== '/api/system/firmware' ||
          !Number.isSafeInteger(size) || size < 4096 || size > 4194304 ||
          !/^[0-9a-f]{64}$/.test(digest)) return null;
      try {
        const image = new URL(entry.url, window.location.href);
        const catalog = new URL(manifestUrl, window.location.href);
        // The firmware must come from the same update host that served the
        // checked manifest. Never use a manifest entry as a remote OTA redirect.
        if (!['http:', 'https:'].includes(image.protocol) ||
            image.origin !== catalog.origin || image.username || image.password ||
            image.pathname.split('/').pop() !== name ||
            image.search || image.hash) return null;
      } catch (_) {
        return null;
      }
      return entry;
    }

    function buildUpgradeComponentRows() {
      const manifest = upgradeManifestState && upgradeManifestState.manifest;
      const manifestUrl = upgradeManifestState && upgradeManifestState.manifestUrl;
      const hasManifest = !!(manifest && typeof manifest === 'object');
      return upgradeComponentDefs
        // Keep the selected RemoteDisplay visible even during a temporary
        // UDP lease lapse under TFT HTTP traffic. A missing lease disables the
        // OTA action (portalUrl/latest stay empty), but must not make the
        // hardware row vanish or conceal ongoing transfer diagnostics.
        .filter((def) => def.key !== 'remote-display' || remoteNextionEnabled)
        .filter((def) => def.key !== 'nextion' || nextionBootTransport !== 'none')
        .map((def) => {
        if (def.key === 'remote-display') {
          // This row is present only for the authenticated, connected
          // Remote Display; a selected but offline UDP transport is not enough.
          // A manifest artifact by itself must never make this row appear.
          const portalUrl = remoteDisplayReady() ? remoteDisplayOtaUrl(remoteNextionIp) : '';
          const latest = portalUrl ? verifiedRemoteFirmwareEntry(manifest, manifestUrl) : null;
          const current = portalUrl
            ? currentUpgradeVersionForComponent('remote-display')
            : { version: '-', build: '-' };
          const available = latest
            ? splitUpgradeVersionStamp(latest.version, latest.buildDate)
            : { version: '-', build: '-' };
          const updateAvailable = !!latest && current.version !== '-' &&
            compareFirmwareVersions(available.version, current.version) > 0;
          return Object.assign({}, def, {
            subtitle: tr('updates.remote.subtitle', 'ESP32 distant · IP {ip}')
              .replace('{ip}', portalUrl ? remoteNextionIp : '-'),
            current: current,
            available: available,
            updateAvailable: updateAvailable,
            statusKnown: true,
            statusMessage: !portalUrl
              ? tr('updates.remote.offline', 'En attente de connexion du Remote Display')
              : latest
                ? tr('updates.remote.ready', 'Connecté · {protocol}').replace('{protocol}', remoteNextionProtocol || 'UDP')
                : tr('updates.remote.noManifest', 'Firmware distant absent du manifeste vérifié'),
            unavailable: !latest,
            actionDisabled: !latest,
            remotePortalUrl: portalUrl,
            entry: latest
          });
        }
        const current = currentUpgradeVersionForComponent(def.key);
        const latest = latestUpgradeEntryForComponent(def.key, manifest, manifestUrl);
        // A responsive HMI or a readable application version is NOT proof
        // that the physical Nextion model was identified. Only the backend
        // manifest selection's identity can safely establish compatibility.
        // Otherwise allow explicit model selection (firmware still validates
        // the hardware identity before sending any bytes).
        const backendNextion = upgradeManifestState && upgradeManifestState.nextion;
        const nextionIdentityKnown = !!(backendNextion
          && backendNextion.display_detected === true
          && String(backendNextion.compatibility || '').trim()
          // The manifest check may predate a display change/reconnection.
          // Never reuse a previous TFT selection for a new physical model.
          && String(backendNextion.compatibility || '').trim() === nextionDisplayCompatibility);
        const remoteNextion = def.key === 'nextion' && remoteNextionEnabled;
        const remoteNextionPortal = remoteNextion && remoteNextionConnected
          ? remoteDisplayOtaUrl(remoteNextionIp) : '';
        // DATA ERROR and first installation can prevent a UART "connect"
        // response. Offer the same explicit manifest-model recovery selector
        // for local AND remote screens. Backend refuses a physical mismatch.
        const recoveryRequired = def.key === 'nextion' && hasManifest
          && !nextionIdentityKnown;
        const recoveryEntries = recoveryRequired
          ? nextionRecoveryEntries(manifest, manifestUrl)
          : [];
        const available = latest
          ? { version: latest.version, build: latest.buildDate }
          : { version: '-', build: '-' };
        const nextionUnavailable = hasManifest && def.key === 'nextion' && nextionIdentityKnown && !latest;
        const missingRecoveryArtifacts = recoveryRequired && recoveryEntries.length === 0;
        const comparableCurrent = current.version && current.version !== '-';
        const comparableAvailable = available.version && available.version !== '-';
        const updateAvailable = !recoveryRequired && !nextionUnavailable && comparableAvailable
          && (!comparableCurrent || compareFirmwareVersions(available.version, current.version) > 0);
        const unavailableMessage = nextionDisplayDetected
          ? tr('updates.nextion.noCompatibleArtifact', 'Aucun firmware Nextion compatible')
          : tr('updates.nextion.notDetected', 'Nextion non détecté');
        const statusMessage = remoteNextion && !remoteNextionPortal
          ? tr('updates.nextion.remoteOffline', 'Remote Display déconnecté : TFT indisponible')
          : (missingRecoveryArtifacts
            ? tr('updates.nextion.noTftInManifest', 'Aucun fichier TFT Nextion dans le manifeste')
            : (recoveryRequired
              ? tr('updates.nextion.manualSelection',
                  'Modèle Nextion non identifié : sélectionnez son modèle pour récupération (DATA ERROR)')
              : (nextionUnavailable ? unavailableMessage : '')));
        const statusKnown = remoteNextion || recoveryRequired || hasManifest;
        return Object.assign({}, def, {
          subtitle: def.key === 'nextion'
            ? (nextionIdentityKnown ? nextionDisplayCompatibility : def.subtitle)
              + (remoteNextion ? ' · Remote Display ' + (remoteNextionIp || '-') : ' · UART')
            : def.subtitle,
          current: current,
          available: available,
          updateAvailable: updateAvailable,
          statusKnown: statusKnown,
          // Nextion remains actionable in recovery mode. A compatible model is
          // selected explicitly instead of disabling the whole row.
          unavailable: false,
          unavailableMessage: '',
          statusMessage: statusMessage,
          recoveryRequired: recoveryRequired,
          // An unavailable firmware with a KNOWN physical identity cannot
          // be forced through the recovery selector. Do not silently repeat
          // the manifest check when the user presses the Update button.
          actionDisabled: (remoteNextion && (!remoteNextionPortal ||
            (!recoveryRequired && (!nextionIdentityKnown || !latest))))
            || nextionUnavailable || missingRecoveryArtifacts,
          remoteNextion: remoteNextion,
          remoteNextionPortal: remoteNextionPortal,
          recoveryEntries: recoveryEntries,
          entry: recoveryRequired ? null : latest
        });
      });
    }

    function appendUpgradeVersionCell(parent, versionInfo) {
      const wrap = document.createElement('div');
      wrap.className = 'update-version-stack';
      const version = document.createElement('strong');
      version.textContent = (versionInfo && versionInfo.version) || '-';
      const build = document.createElement('span');
      build.textContent = (versionInfo && versionInfo.build) || '-';
      wrap.appendChild(version);
      wrap.appendChild(build);
      parent.appendChild(wrap);
    }

    function createUpgradeComponentBadge(row, sizeClass) {
      const badge = document.createElement('span');
      badge.className = 'update-component-badge update-component-' + row.tone + (sizeClass ? ' ' + sizeClass : '');
      const icon = document.createElement('span');
      icon.className = 'ui-msr';
      icon.setAttribute('aria-hidden', 'true');
      icon.textContent = row.icon;
      badge.appendChild(icon);
      return badge;
    }

    function upgradeStatusLabel(row) {
      if (!row || !row.statusKnown) return '';
      if (row.statusMessage) return row.statusMessage;
      if (row.unavailable) return row.unavailableMessage;
      if (row.updateAvailable) return tr('updates.status.available', 'Mise à jour disponible');
      return tr('updates.status.current', 'À jour');
    }

    function createUpgradeStatusBadge(row) {
      if (!row || !row.statusKnown) return null;
      const badge = document.createElement('span');
      badge.className = 'update-status-badge ' + (row.key === 'remote-display'
        ? (row.entry ? 'is-available' : 'is-unavailable')
        : row.statusMessage
        ? 'is-unavailable'
        : (row.unavailable
        ? 'is-unavailable'
        : (row.updateAvailable ? 'is-available' : 'is-current')));
      badge.textContent = upgradeStatusLabel(row);
      return badge;
    }

    function createUpgradeActionControl(row) {
      const control = document.createElement('div');
      control.className = 'update-action-control';
      // All firmware bytes go directly from the browser into the remote ESP32.
      // An embedded same-origin remote portal relays display-only progress via
      // postMessage, without adding network polling during the OTA upload.
      if (row && row.key === 'remote-display') {
        const ready = remoteDisplayReady() && !!row.remotePortalUrl && !!row.entry;
        const action = document.createElement('button');
        action.type = 'button';
        action.className = 'update-action-btn';
        action.disabled = !ready;
        const icon = document.createElement('span');
        icon.className = 'ui-msr';
        icon.setAttribute('aria-hidden', 'true');
        icon.textContent = 'system_update_alt';
        const label = document.createElement('span');
        label.textContent = tr('updates.remote.update', 'Mettre à jour Remote Display');
        action.appendChild(icon);
        action.appendChild(label);
        action.title = ready
          ? tr('updates.remote.updateHint', 'Installer le firmware du manifeste sur {ip}')
              .replace('{ip}', remoteNextionIp)
          : tr('updates.remote.noManifest', 'Firmware distant absent du manifeste vérifié');
        if (ready) bindClickAction(action, () => {
          if (!remoteDisplayReady() || !verifiedRemoteFirmwareEntry(
              upgradeManifestState.manifest, upgradeManifestState.manifestUrl)) return;
          if (!confirmUpgradeLaunch(row.entry)) return;
          openRemoteDisplayOtaMonitor(row.remotePortalUrl,
            { mode: 'firmware', entry: row.entry });
        });
        control.appendChild(action);
        return control;
      }
      let selectedEntry = row && row.entry;

      if (row && row.recoveryRequired && row.recoveryEntries.length > 0) {
        const select = document.createElement('select');
        select.className = 'update-nextion-model-select';
        select.setAttribute('aria-label', tr('updates.nextion.selectModel', 'Sélectionner le modèle Nextion'));
        const placeholder = document.createElement('option');
        placeholder.value = '';
        placeholder.textContent = tr('updates.nextion.selectModel', 'Sélectionner le modèle Nextion');
        select.appendChild(placeholder);
        row.recoveryEntries.forEach((entry, index) => {
          const option = document.createElement('option');
          option.value = String(index);
          option.textContent = entry.compatibility + ' · v' + entry.version;
          select.appendChild(option);
        });
        select.addEventListener('change', () => {
          const index = Number.parseInt(select.value, 10);
          selectedEntry = Number.isInteger(index) ? row.recoveryEntries[index] : null;
        });
        control.appendChild(select);
      }

      const button = document.createElement('button');
      button.type = 'button';
      button.className = 'update-action-btn';
      const icon = document.createElement('span');
      icon.className = 'ui-msr';
      icon.setAttribute('aria-hidden', 'true');
      icon.textContent = 'system_update_alt';
      const label = document.createElement('span');
      label.textContent = row && row.key === 'flowio'
        ? tr('updates.updateFlowioButton', 'Mettre à jour Flow.io')
        : tr('updates.updateButton', 'Mettre à jour');
      button.appendChild(icon);
      button.appendChild(label);
      const isNextion = row && row.key === 'nextion';
      button.disabled = !!(row && row.actionDisabled) || (!isNextion && (!!(row && row.unavailable) || !(selectedEntry && selectedEntry.endpoint && selectedEntry.url)));
      button.title = tr('updates.updateButton', 'Mettre à jour');
      bindClickAction(button, () => {
        // A single logical Nextion: the same update action follows the active
        // transport. Never send a remote TFT to Waveshare's local UART.
        if (row && row.key === 'nextion' && row.remoteNextion) {
          const recoveryChosen = !!(row.recoveryRequired && selectedEntry &&
            row.recoveryEntries.some((entry) => entry === selectedEntry &&
              entry.compatibility === entry.artifact.display_compatibility));
          if (!row.remoteNextionPortal || !selectedEntry || !selectedEntry.url ||
              (row.recoveryRequired ? !recoveryChosen
                : selectedEntry.artifact.display_compatibility !== nextionDisplayCompatibility)) {
            setUpgradeMessage(row.recoveryRequired
              ? tr('updates.nextion.selectModelRequired',
                  'Sélectionnez le modèle exact du Nextion pour la récupération.')
              : tr('updates.nextion.remoteIdentityPending',
                  'Lecture du modèle Nextion via Remote Display en attente'));
            return;
          }
          if (!confirmUpgradeLaunch(selectedEntry)) return;
          return openRemoteDisplayOtaMonitor(row.remoteNextionPortal,
            { mode: 'nextion', entry: selectedEntry });
        }
        if (!selectedEntry || !selectedEntry.endpoint || !selectedEntry.url) {
          if (row && row.recoveryRequired && row.recoveryEntries.length > 0) {
            setUpgradeMessage(tr('updates.nextion.selectModelRequired', 'Sélectionnez le modèle Nextion avant de continuer.'));
            const select = control.querySelector('select');
            if (select) select.focus();
            return;
          }
          return checkFirmwareUpdates();
        }
        if (!confirmUpgradeLaunch(selectedEntry)) return;
        // A firmware-only URL is not safe: resolve the paired A/B manifest
        // of the selected version. The build exporter publishes this layout.
        const pairedUrl = row && row.key === 'flowio'
          ? new URL('flowio-release-' + encodeURIComponent(selectedEntry.version) + '.json',
                    selectedEntry.url).href
          : selectedEntry.url;
        return startUpgrade(selectedEntry.target, pairedUrl, selectedEntry.endpoint);
      });
      control.appendChild(button);
      return control;
    }

    function renderUpgradeTable(rows) {
      if (!upgradeTableBody) return;
      upgradeTableBody.innerHTML = '';
      rows.forEach((row) => {
        const trEl = document.createElement('tr');
        if (row.unavailable) {
          trEl.className = 'is-disabled';
        }

        const componentCell = document.createElement('td');
        const component = document.createElement('div');
        component.className = 'update-component-cell';
        component.appendChild(createUpgradeComponentBadge(row, ''));
        const copy = document.createElement('div');
        const title = document.createElement('strong');
        title.textContent = row.title;
        const sub = document.createElement('span');
        sub.textContent = '(' + row.subtitle + ')';
        copy.appendChild(title);
        copy.appendChild(sub);
        component.appendChild(copy);
        componentCell.appendChild(component);
        trEl.appendChild(componentCell);

        const currentCell = document.createElement('td');
        appendUpgradeVersionCell(currentCell, row.current);
        trEl.appendChild(currentCell);

        const availableCell = document.createElement('td');
        appendUpgradeVersionCell(availableCell, row.available);
        trEl.appendChild(availableCell);

        const statusCell = document.createElement('td');
        const statusBadge = createUpgradeStatusBadge(row);
        if (statusBadge) statusCell.appendChild(statusBadge);
        trEl.appendChild(statusCell);

        const actionCell = document.createElement('td');
        actionCell.appendChild(createUpgradeActionControl(row));
        trEl.appendChild(actionCell);

        upgradeTableBody.appendChild(trEl);
      });
    }

    // The browser only sends metadata to the paired Remote Display iframe.
    // The remote ESP32 downloads the image itself and returns real Flash
    // progress over one same-origin streaming HTTP response; no status polls.
    let remoteOtaMonitor = null;

    function remoteOtaNonce() {
      const bytes = new Uint8Array(16);
      window.crypto.getRandomValues(bytes);
      return Array.from(bytes, (part) => part.toString(16).padStart(2, '0')).join('');
    }

    function remoteOtaSha256Hex(buffer) {
      const bytes = new Uint8Array(buffer);
      const K = [
        0x428a2f98,0x71374491,0xb5c0fbcf,0xe9b5dba5,0x3956c25b,0x59f111f1,0x923f82a4,0xab1c5ed5,
        0xd807aa98,0x12835b01,0x243185be,0x550c7dc3,0x72be5d74,0x80deb1fe,0x9bdc06a7,0xc19bf174,
        0xe49b69c1,0xefbe4786,0x0fc19dc6,0x240ca1cc,0x2de92c6f,0x4a7484aa,0x5cb0a9dc,0x76f988da,
        0x983e5152,0xa831c66d,0xb00327c8,0xbf597fc7,0xc6e00bf3,0xd5a79147,0x06ca6351,0x14292967,
        0x27b70a85,0x2e1b2138,0x4d2c6dfc,0x53380d13,0x650a7354,0x766a0abb,0x81c2c92e,0x92722c85,
        0xa2bfe8a1,0xa81a664b,0xc24b8b70,0xc76c51a3,0xd192e819,0xd6990624,0xf40e3585,0x106aa070,
        0x19a4c116,0x1e376c08,0x2748774c,0x34b0bcb5,0x391c0cb3,0x4ed8aa4a,0x5b9cca4f,0x682e6ff3,
        0x748f82ee,0x78a5636f,0x84c87814,0x8cc70208,0x90befffa,0xa4506ceb,0xbef9a3f7,0xc67178f2
      ];
      const h = [0x6a09e667,0xbb67ae85,0x3c6ef372,0xa54ff53a,
                 0x510e527f,0x9b05688c,0x1f83d9ab,0x5be0cd19];
      const paddedSize = Math.ceil((bytes.length + 9) / 64) * 64;
      const padded = new Uint8Array(paddedSize);
      padded.set(bytes);
      padded[bytes.length] = 0x80;
      const data = new DataView(padded.buffer);
      data.setUint32(paddedSize - 8, Math.floor(bytes.length * 8 / 0x100000000), false);
      data.setUint32(paddedSize - 4, (bytes.length * 8) >>> 0, false);
      const w = new Uint32Array(64);
      const rotr = (x, n) => (x >>> n) | (x << (32 - n));
      for (let offset = 0; offset < paddedSize; offset += 64) {
        for (let i = 0; i < 16; ++i) w[i] = data.getUint32(offset + i * 4, false);
        for (let i = 16; i < 64; ++i) {
          const s0 = rotr(w[i - 15], 7) ^ rotr(w[i - 15], 18) ^ (w[i - 15] >>> 3);
          const s1 = rotr(w[i - 2], 17) ^ rotr(w[i - 2], 19) ^ (w[i - 2] >>> 10);
          w[i] = (w[i - 16] + s0 + w[i - 7] + s1) >>> 0;
        }
        let [a,b,c,d,e,f,g,hh] = h;
        for (let i = 0; i < 64; ++i) {
          const S1 = rotr(e, 6) ^ rotr(e, 11) ^ rotr(e, 25);
          const ch = (e & f) ^ (~e & g);
          const t1 = (hh + S1 + ch + K[i] + w[i]) >>> 0;
          const S0 = rotr(a, 2) ^ rotr(a, 13) ^ rotr(a, 22);
          const maj = (a & b) ^ (a & c) ^ (b & c);
          const t2 = (S0 + maj) >>> 0;
          hh = g; g = f; f = e; e = (d + t1) >>> 0;
          d = c; c = b; b = a; a = (t1 + t2) >>> 0;
        }
        [a,b,c,d,e,f,g,hh].forEach((value,i) => { h[i] = (h[i] + value) >>> 0; });
      }
      return h.map((n) => n.toString(16).padStart(8, '0')).join('');
    }

    async function remoteOtaFirmwareDigest(buffer) {
      if (window.crypto && window.crypto.subtle) {
        const hash = await window.crypto.subtle.digest('SHA-256', buffer);
        return Array.from(new Uint8Array(hash), (n) => n.toString(16).padStart(2, '0')).join('');
      }
      return remoteOtaSha256Hex(buffer);
    }

    // Remote Display 0.7.1/0.7.2 cannot pull HTTP or respond to the
    // iframe bridge. The 0.7.1 device must already use dual OTA partitions;
    // the earliest single-slot 0.7.1 cannot update via its HTTP firmware API.
    // Flow.io relays the image from its existing release host to the
    // authenticated UDP peer. Firmware is first staged in
    // Flow.io PSRAM and SHA-256 verified BEFORE its legacy HTTP POST.
    // No browser file selection, no CORS, and no release-server changes.
    async function startLegacyRemoteFirmwareTransfer(monitor) {
      if (!monitor || remoteOtaMonitor !== monitor || monitor.downloadStarted) return;
      monitor.downloadStarted = true;
      monitor.close.disabled = true;
      try {
        const release = verifiedRemoteFirmwareEntry(
          upgradeManifestState.manifest, upgradeManifestState.manifestUrl);
        const current = currentUpgradeVersionForComponent('remote-display').version;
        if (!release || !monitor.entry || release.url !== monitor.entry.url ||
            !remoteDisplayReady() ||
            new URL(remoteDisplayOtaUrl(remoteNextionIp)).origin !== monitor.origin) {
          throw new Error('Remote Display déconnecté ou manifeste modifié');
        }
        // Support 0.7.1 devices with dual OTA slots, retain 0.7.2 migration,
        // and recover 0.7.3+ peers only BEFORE a native firmware upload.
        // Protect against downgrades; the S3 additionally verifies SHA-256
        // and checks the authenticated UDP peer before any HTTP firmware POST.
        if (current && current !== '-' &&
            (!/^\d+\.\d+\.\d+$/.test(current) ||
             compareFirmwareVersions(current, '0.7.1') < 0 ||
             compareFirmwareVersions(String(release.version), current) < 0)) {
          throw new Error('Relais OTA refusé : firmware distant non reconnu ou destination plus ancienne (' + current + ')');
        }
        monitor.status.textContent =
          'Relais OTA par Flow.io : téléchargement HTTP puis vérification SHA-256' +
          (monitor.fallbackReason ? ' (canal natif : ' + String(monitor.fallbackReason).slice(0, 100) + ')' : '') + '…';
        const params = new URLSearchParams({
          filename: String(release.artifact.path),
          size: String(release.artifact.size),
          sha256: String(release.artifact.sha256).toLowerCase()
        });
        const response = await fetch('/api/upgrade/remote-legacy/start', {
          method: 'POST',
          cache: 'no-store',
          body: params
        });
        const started = await response.json().catch(() => null);
        if (!response.ok || !started || started.ok !== true) {
          throw new Error(started && started.error ||
            'Serveur Flow.io incompatible avec la migration automatique (HTTP ' + response.status + ')');
        }

        // Tiny same-origin status reads only. Neither Remote Display nor the
        // release server is polled, and no status call occurs inside Flash.
        for (let attempt = 0; attempt < 400; ++attempt) {
          await new Promise((resolve) => setTimeout(resolve, 2000));
          if (remoteOtaMonitor !== monitor) return;
          const stateResponse = await fetch('/api/upgrade/remote-legacy/status', {
            cache: 'no-store'
          });
          if (!stateResponse.ok) continue;
          const state = await stateResponse.json();
          if (!state || state.ok !== true) continue;
          const sent = Number(state.sent);
          const total = Number(state.total);
          const frac = Number.isFinite(sent) && Number.isFinite(total) &&
            total > 0 && sent >= 0 && sent <= total ? sent / total : 0;
          const phase = String(state.stage || '');
          let percent = 0;
          if (phase === 'downloading') {
            percent = Math.floor(frac * 45);
            monitor.status.textContent =
              'Flow.io télécharge le firmware depuis le serveur HTTP : ' + sent + ' / ' + total + ' octets';
          } else if (phase === 'verifying') {
            percent = 47;
            monitor.status.textContent = 'Vérification SHA-256 du firmware en PSRAM…';
          } else if (phase === 'waiting_peer') {
            percent = 47;
            monitor.status.textContent =
              'Firmware SHA-256 vérifié. Réauthentification UDP du Remote Display (' +
              remoteNextionIp + ') avant transfert HTTP…';
          } else if (phase === 'uploading') {
            percent = 50 + Math.floor(frac * 45);
            monitor.status.textContent =
              'Envoi direct de Flow.io vers Remote Display (' + remoteNextionIp +
              ') : ' + sent + ' / ' + total + ' octets';
          } else if (phase === 'confirming') {
            percent = 97;
            monitor.status.textContent =
              'Firmware transféré. Attente du redémarrage et de la confirmation UDP…';
          } else if (phase === 'done') {
            monitor.meter.value = 100;
            monitor.percent.textContent = '100%';
            monitor.status.textContent =
              'Remote Display ' + String(monitor.entry.version) +
              ' confirmé par UDP. Mise à jour terminée.';
            monitor.close.disabled = false;
            monitor.finished = true;
            return;
          } else if (phase === 'error') {
            throw new Error(String(state.error || 'Échec de la migration'));
          }
          monitor.meter.value = Math.max(monitor.meter.value, percent);
          monitor.percent.textContent = monitor.meter.value + '%';
        }
        throw new Error('Délai de confirmation dépassé ; vérifier la version du Remote Display');
      } catch (error) {
        if (remoteOtaMonitor !== monitor) return;
        const reason = String(error && error.message || error);
        monitor.status.textContent = 'Mise à jour interrompue : ' +
          (reason === 'udp_peer_reconnect_timeout'
            ? 'liaison UDP non rétablie avec le Remote Display initial après 15 s'
            : reason === 'udp_peer_changed'
              ? 'l’adresse IP du Remote Display authentifié a changé ; transfert annulé'
              : reason);
        monitor.close.disabled = false;
        monitor.finished = true;
      }
    }

    function startRemoteFirmwareUpload(monitor) {
      try {
        const release = verifiedRemoteFirmwareEntry(
          upgradeManifestState.manifest, upgradeManifestState.manifestUrl);
        if (!release || release.url !== monitor.entry.url ||
            !remoteDisplayReady() ||
            new URL(remoteDisplayOtaUrl(remoteNextionIp)).origin !== monitor.origin ||
            !monitor.frame.contentWindow) {
          throw new Error('Remote Display déconnecté ou manifeste modifié');
        }
        // Older firmware has no /api/system/firmware/pull handler. Do not retry
        // a CORS-rejected browser download or claim a stalled 0% is active.
        if (!monitor.pullSupported) {
          // A peer with an older optional bridge may emit "ready" without
          // supporting pull; onStatus reserved the flag before dispatch.
          monitor.downloadStarted = false;
          void startLegacyRemoteFirmwareTransfer(monitor);
          return;
        }
        const image = new URL(release.url, window.location.href);
        if (image.protocol !== 'http:' ||
            !/^\d{1,3}(?:\.\d{1,3}){3}$/.test(image.hostname) ||
            image.search || image.hash || image.username || image.password ||
            image.pathname !== new URL(release.artifact.path, upgradeManifestState.manifestUrl).pathname ||
            Number(release.artifact.size) > 0x180000) {
          throw new Error('URL du firmware invalide pour le téléchargement HTTP direct sur le LAN');
        }
        monitor.status.textContent = tr('updates.remote.directPull',
          'Téléchargement HTTP direct sur Remote Display, puis écriture Flash par blocs de 256 octets…');
        // Only a short manifest-validated control message travels through the
        // parent iframe. The firmware never passes through Flow.io or browser.
        monitor.frame.contentWindow.postMessage({
          protocol: 'flowio-remote-ota-v1',
          channel: monitor.channel, mode: 'firmware', command: 'pull-url',
          filename: String(release.artifact.path),
          url: image.href,
          size: Number(release.artifact.size),
          sha256: String(release.artifact.sha256).toLowerCase()
        }, monitor.origin);
      } catch (error) {
        if (remoteOtaMonitor !== monitor) return;
        monitor.status.textContent = tr('updates.remote.downloadFailed',
          'Mise à jour Remote Display indisponible : {reason}')
          .replace('{reason}', String(error && error.message || error));
        monitor.close.disabled = false;
        monitor.finished = true;
      }
    }

    // The TFT selection comes from the same signed/validated release catalog
    // and UART identity as the ordinary local-Nextion update. For a remote
    // Nextion, send ONLY this bounded metadata to the paired Remote Display.
    // It directly fetches the image via HTTP and programs its own UART.
    // The parent browser's URL can be a hostname, HTTPS proxy or alternate
    // port even when the UDP peer is correctly paired to Flow.io's LAN IP.
    // Avoid browser-origin trust altogether for the remote TFT path: a
    // same-origin command to the S3 starts a dedicated worker; the remote
    // authorizes the incoming HTTP peer by its ACTUAL UDP-paired source IP.
    async function startRemoteNextionFirmwareTransfer(monitor) {
      if (!monitor || remoteOtaMonitor !== monitor || monitor.mode !== 'nextion' ||
          monitor.downloadStarted || monitor.finished) return;
      monitor.downloadStarted = true;
      monitor.close.disabled = true;
      try {
        const tft = monitor.entry;
        const artifact = tft && tft.artifact;
        const isRecovery = !!(tft && tft.recovery === true);
        const release = isRecovery
          ? nextionRecoveryEntries(upgradeManifestState.manifest, upgradeManifestState.manifestUrl)
            .find((entry) => entry.compatibility === tft.compatibility &&
              entry.url === tft.url && entry.artifact.path === artifact.path &&
              entry.artifact.sha256 === artifact.sha256 &&
              Number(entry.artifact.size) === Number(artifact.size))
          : latestUpgradeEntryForComponent('nextion',
            upgradeManifestState.manifest, upgradeManifestState.manifestUrl);
        const selectedModel = isRecovery ? String(tft.compatibility || '') : nextionDisplayCompatibility;
        if (!release || !tft || release.url !== tft.url ||
            !artifact || release.artifact.path !== artifact.path ||
            !remoteDisplayReady() || !selectedModel ||
            String(artifact.display_compatibility || '') !== selectedModel ||
            (isRecovery && nextionDisplayDetected && nextionDisplayCompatibility &&
              nextionDisplayCompatibility !== selectedModel)) {
          throw new Error('Modèle Nextion, Remote Display ou manifeste modifié');
        }
        const name = String(artifact.path || '');
        const size = Number(artifact.size);
        const sha256 = String(artifact.sha256 || '').trim().toLowerCase();
        if (!/^FlowIO_Nextion_NX[A-Za-z0-9_-]+-\d+\.\d+\.\d+\.tft$/.test(name) ||
            !name.startsWith('FlowIO_Nextion_' + selectedModel + '-') ||
            !Number.isSafeInteger(size) || size < 256 ||
            size > 8 * 1024 * 1024 || !/^[0-9a-f]{64}$/.test(sha256)) {
          throw new Error('Fichier TFT incompatible avec le manifeste vérifié');
        }
        monitor.status.textContent =
          (isRecovery ? 'Récupération du Nextion ' : 'Démarrage OTA du Nextion ') +
          selectedModel + ' depuis Flow.io vers le Remote Display appairé…';
        const params = new URLSearchParams({
          filename: name, size: String(size), sha256
        });
        if (isRecovery) params.set('recovery_model', selectedModel);
        const response = await fetch('/api/upgrade/remote-nextion/start', {
          method: 'POST', cache: 'no-store', body: params
        });
        const started = await response.json().catch(() => null);
        if (!response.ok || !started || started.ok !== true) {
          throw new Error(started && started.error ||
            'Démarrage TFT refusé par Flow.io : HTTP ' + response.status);
        }
        // Progress uses tiny same-origin reads on Flow.io. The S3 never
        // polls the remote: it reads the SAME HTTP connection that started
        // the TFT operation, and its status reflects the real UART ACKs.
        for (let attempt = 0; attempt < 600; ++attempt) {
          await new Promise((resolve) => setTimeout(resolve, 1500));
          if (remoteOtaMonitor !== monitor) return;
          const stateResponse = await fetch('/api/upgrade/remote-nextion/status', {
            cache: 'no-store'
          });
          if (!stateResponse.ok) continue;
          const state = await stateResponse.json().catch(() => null);
          if (!state || state.ok !== true) continue;
          const phase = String(state.phase || '');
          const sent = Number(state.sent);
          const total = Number(state.total);
          const fraction = Number.isSafeInteger(sent) &&
            total === size && sent >= 0 && sent <= total ? sent / total : 0;
          let percent = 0;
          if (phase === 'connecting') {
            monitor.status.textContent =
              'Connexion HTTP sécurisée de Flow.io vers le Remote Display appairé…';
          } else if (phase === 'verifying') {
            percent = Math.floor(fraction * 30);
            monitor.status.textContent =
              'Téléchargement et vérification SHA-256 du TFT : ' +
              sent.toLocaleString() + ' / ' + total.toLocaleString() + ' octets';
          } else if (phase === 'verified') {
            percent = 30;
            monitor.status.textContent =
              'TFT vérifié. Transfert UART vers Nextion en cours…';
          } else if (phase === 'uploading') {
            percent = 30 + Math.floor(fraction * 65);
            monitor.status.textContent =
              'Transfert UART Nextion acquitté : ' +
              sent.toLocaleString() + ' / ' + total.toLocaleString() + ' octets';
          } else if (phase === 'done') {
            monitor.meter.value = 100;
            monitor.percent.textContent = '100%';
            monitor.status.textContent =
              'TFT ' + name + ' programmé et acquitté par le Nextion.';
            monitor.close.disabled = false;
            monitor.finished = true;
            return;
          } else if (phase === 'error') {
            throw new Error(String(state.error || 'Erreur pendant la mise à jour TFT'));
          }
          monitor.meter.value = Math.max(monitor.meter.value, percent);
          monitor.percent.textContent = monitor.meter.value + '%';
        }
        throw new Error('Délai de programmation TFT dépassé. Vérifiez le Nextion avant de réessayer.');
      } catch (error) {
        if (remoteOtaMonitor !== monitor) return;
        monitor.status.textContent = 'Mise à jour TFT interrompue : ' +
          String(error && error.message || error);
        monitor.close.disabled = false;
        monitor.finished = true;
      }
    }

    // Do not wait indefinitely if an embedded firmware iframe is blocked.
    // A validated S3 relay can recover BEFORE the remote Flash transfer
    // starts; never auto-retry a partial or failed native transfer.
    function handleRemoteOtaHandshakeTimeout(monitor) {
      if (!monitor || monitor.mode !== 'firmware' ||
          remoteOtaMonitor !== monitor || monitor.downloadStarted ||
          monitor.handshakeFailed) return;
      monitor.handshakeTimer = null;
      if (!remoteDisplayReady() ||
          new URL(remoteDisplayOtaUrl(remoteNextionIp)).origin !== monitor.origin) {
        monitor.status.textContent = tr('updates.remote.peerLost',
          'Remote Display déconnecté : mise à jour annulée avant transfert.');
        monitor.close.disabled = false;
        monitor.finished = true;
        return;
      }
      monitor.handshakeFailed = true;
      // The S3 uses the UDP-authenticated peer IP and validates the OTA hash.
      monitor.fallbackReason = 'delai_de_connexion_canal_natif';
      void startLegacyRemoteFirmwareTransfer(monitor);
    }

    function onRemoteOtaProgressMessage(event) {
      const monitor = remoteOtaMonitor;
      if (!monitor || !monitor.frame || event.source !== monitor.frame.contentWindow
          || event.origin !== monitor.origin) return;
      const data = event.data;
      if (!data || data.protocol !== 'flowio-remote-ota-v1'
          || data.channel !== monitor.channel
          || (data.mode && data.mode !== monitor.mode)) return;
      const phase = String(data.phase || '');
      if (!['ready', 'verify', 'verified', 'upload', 'accepted', 'reconnect', 'complete', 'unverified', 'error'].includes(phase)) return;
      if (phase === 'ready' || phase === 'error') {
        if (monitor.handshakeTimer !== null) {
          clearTimeout(monitor.handshakeTimer);
          monitor.handshakeTimer = null;
        }
        // A late "ready" must never overwrite active transfer status or
        // start another flashing operation after legacy migration began.
        if (phase === 'ready' && monitor.downloadStarted) return;
        if (phase === 'error' && !monitor.downloadStarted) {
          monitor.handshakeFailed = true;
          // The remote denied the embedded HTTP bridge before any native
          // pull request, so no Flash write started. Fall back only if the
          // authenticated UDP peer is still the exact same Remote Display.
          // An error AFTER the native pull begins must NEVER auto-retry.
          if (monitor.mode === 'firmware' && remoteDisplayReady() &&
              new URL(remoteDisplayOtaUrl(remoteNextionIp)).origin === monitor.origin) {
            monitor.fallbackReason = typeof data.error === 'string' && data.error
              ? data.error.slice(0, 100) : 'canal_http_refuse_avant_transfert';
            void startLegacyRemoteFirmwareTransfer(monitor);
            return;
          }
        }
      }
      if (phase === 'verify' || phase === 'upload') {
        const sent = Number(data.sent);
        const total = Number(data.total);
        if (!Number.isFinite(sent) || !Number.isFinite(total)
            || sent < 0 || total <= 0 || sent > total) return;
        if (phase === 'verify' && monitor.mode !== 'nextion') return;
        const percent = monitor.mode === 'nextion'
          ? (phase === 'verify' ? Math.floor(30 * sent / total)
              : 30 + Math.floor(65 * sent / total))
          : Math.floor(sent * 100 / total);
        monitor.meter.value = Math.max(monitor.meter.value, percent);
        monitor.percent.textContent = monitor.meter.value + '%';
        monitor.status.textContent = (phase === 'verify'
          ? 'Vérification SHA-256 du TFT : {sent} / {total} octets'
          : monitor.mode === 'nextion'
            ? 'Transfert UART Nextion acquitté : {sent} / {total} octets'
            : tr('updates.remote.uploading', 'Transfert réel : {sent} / {total} octets'))
          .replace('{sent}', sent.toLocaleString())
          .replace('{total}', total.toLocaleString());
      } else if (phase === 'verified' && monitor.mode === 'nextion') {
        monitor.meter.value = Math.max(monitor.meter.value, 30);
        monitor.percent.textContent = monitor.meter.value + '%';
        monitor.status.textContent =
          'SHA-256 vérifié. Programmation UART du Nextion en cours ; ne coupez pas l’alimentation.';
      } else {
        const labels = {
          ready: tr('updates.remote.manifestReady', 'Firmware du manifeste sélectionné : téléchargement automatique en préparation…'),
          accepted: tr('updates.remote.accepted', 'Firmware accepté par le Remote Display. Redémarrage en cours.'),
          reconnect: tr('updates.remote.reconnect', 'Attente du nouveau démarrage de l’ESP32 distant.'),
          complete: tr('updates.remote.complete', 'Redémarrage du Remote Display confirmé.'),
          unverified: tr('updates.remote.unverified',
            'Le firmware a été accepté, mais le nouveau démarrage n’a pas pu être confirmé.'),
          error: tr('updates.remote.failed', 'Mise à jour distante interrompue ou refusée.')
        };
        const nextionLabels = {
          ready: tr('updates.nextion.remoteChooseFile',
            'Téléchargez le TFT compatible ci-dessous, puis sélectionnez-le dans le formulaire distant.'),
          accepted: tr('updates.nextion.remoteAccepted',
            'Firmware TFT reçu et validé par le Remote Display.'),
          reconnect: tr('updates.nextion.remoteFlashing', 'Programmation UART du Nextion en cours.'),
          complete: tr('updates.nextion.remoteComplete',
            'Transfert UART du TFT terminé et acquitté. Vérifiez le redémarrage de l’écran.'),
          unverified: tr('updates.nextion.remoteUnverified',
            'TFT envoyé, mais l’état final de l’écran reste à vérifier.'),
          error: tr('updates.nextion.remoteFailed',
            'Mise à jour TFT refusée ou interrompue ; vérifiez le modèle et la connexion.')
        };
        monitor.status.textContent = (monitor.mode === 'nextion' ? nextionLabels : labels)[phase];
        if (phase === 'error' &&
            typeof data.error === 'string' && data.error.length) {
          monitor.status.textContent += ' · ' + data.error.slice(0, 120);
        }
        if (phase === 'accepted' || phase === 'reconnect') {
          monitor.meter.value = Math.max(monitor.meter.value, 100);
          monitor.percent.textContent = tr('updates.remote.sent', '100 % transféré');
        }
        if (phase === 'complete' || phase === 'unverified' || phase === 'error') {
          monitor.close.disabled = false;
          monitor.finished = true;
        }
      }
      if (phase === 'verify' || phase === 'verified' || phase === 'upload' ||
          phase === 'accepted' || phase === 'reconnect') {
        monitor.close.disabled = true; // never close an active OTA accidentally
      }
      // The Nextion route is driven only by Flow.io's same-origin HTTP API.
      // Ignore unsolicited iframe "ready" messages for a TFT; no browser
      // cross-IP privilege is necessary or permitted for this action.
      if (phase === 'ready' && monitor.mode === 'firmware' &&
          monitor.entry && !monitor.downloadStarted && !monitor.handshakeFailed) {
        monitor.pullSupported = data.auto_pull_v1 === true;
        monitor.bridgeSupported = data.auto_upload_v1 === true;
        monitor.downloadStarted = true;
        monitor.close.disabled = true;
        void startRemoteFirmwareUpload(monitor);
      }
    }

    function openRemoteDisplayOtaMonitor(remoteUrl, options) {
      const mode = options && options.mode === 'nextion' ? 'nextion' : 'firmware';
      const tft = mode === 'nextion' && options ? options.entry : null;
      const remoteFw = mode === 'firmware' && options ? options.entry : null;
      // The ESP32 firmware path is manifest-only; the Nextion keeps its
      // existing separate, model-checked recovery path.
      if (mode === 'firmware' && (!remoteDisplayReady() || !remoteFw ||
          !verifiedRemoteFirmwareEntry(upgradeManifestState.manifest,
                                       upgradeManifestState.manifestUrl))) return;
      if (mode === 'nextion' && (!tft || !tft.artifact || !tft.url
          || (tft.recovery
            ? !nextionRecoveryEntries(upgradeManifestState.manifest,
                upgradeManifestState.manifestUrl)
              .some((entry) => entry.compatibility === tft.compatibility &&
                entry.url === tft.url && entry.artifact.sha256 === tft.artifact.sha256 &&
                entry.artifact.path === tft.artifact.path &&
                Number(entry.artifact.size) === Number(tft.artifact.size))
            : tft.artifact.display_compatibility !== nextionDisplayCompatibility)
          || !/^FlowIO_Nextion_NX[A-Za-z0-9_-]+-\d+\.\d+\.\d+\.tft$/.test(String(tft.artifact.path || '')))) return;
      const url = new URL(remoteUrl, window.location.href);
      if (url.protocol !== 'http:' || url.username || url.password
          || !remoteDisplayOtaUrl(url.hostname)
          || url.origin === window.location.origin) return;
      if (remoteOtaMonitor && remoteOtaMonitor.frame.isConnected) {
        if (!remoteOtaMonitor.finished &&
            remoteOtaMonitor.mode === mode &&
            (mode !== 'firmware' ||
             (remoteOtaMonitor.entry && remoteFw &&
              remoteOtaMonitor.entry.version === remoteFw.version))) {
          (mode === 'firmware' ? remoteOtaMonitor.panel : remoteOtaMonitor.frame)
            .scrollIntoView({ block: 'center', behavior: 'smooth' });
          return;
        }
        // Never dispose an uploader that may still be writing Flash.
        if (remoteOtaMonitor.close.disabled) return;
        remoteOtaMonitor.close.click();
      }
      if (!upgradeTableBody) return;
      const table = upgradeTableBody.closest('table');
      if (!table || !table.parentElement) return;
      const panel = document.createElement('section');
      panel.className = 'remote-ota-monitor';
      const header = document.createElement('div');
      header.className = 'remote-ota-monitor-head';
      const heading = document.createElement('strong');
      heading.textContent = (mode === 'nextion'
        ? tr('updates.nextion.remoteHeading', 'Mise à jour Nextion via Remote Display · {ip}')
        : tr('updates.remote.heading', 'Mise à jour du Remote Display · {ip}'))
        .replace('{ip}', url.hostname);
      const close = document.createElement('button');
      close.type = 'button';
      close.className = 'btn-tonal';
      close.textContent = tr('updates.dismiss', 'Fermer');
      header.appendChild(heading);
      header.appendChild(close);
      const status = document.createElement('p');
      status.setAttribute('role', 'status');
      status.textContent = mode === 'nextion'
        ? 'Firmware TFT ' + String(tft.version) + ' sélectionné depuis le manifeste. Vérification du modèle et du SHA-256…'
        : tr('updates.remote.manifestSelection', 'Firmware {version} sélectionné automatiquement depuis le manifeste.')
          .replace('{version}', remoteFw.version);
      const progressWrap = document.createElement('div');
      progressWrap.className = 'remote-ota-meter';
      const meter = document.createElement('progress');
      meter.max = 100;
      meter.value = 0;
      const percent = document.createElement('span');
      percent.textContent = '0%';
      progressWrap.appendChild(meter);
      progressWrap.appendChild(percent);
      const note = document.createElement('p');
      note.className = 'remote-ota-note';
      note.textContent = mode === 'nextion'
        ? 'Le Remote Display télécharge et vérifie le TFT par SHA-256, puis le programme par UART avec acquittement. Progression lue uniquement depuis Flow.io, sans sondage HTTP du Remote Display.'
        : tr('updates.remote.note',
          'Progression réelle des octets téléchargés et écrits dans la partition OTA. Aucun sondage pendant le transfert.');
      const frame = document.createElement('iframe');
      frame.className = 'remote-ota-iframe';
      frame.setAttribute('sandbox', 'allow-scripts allow-same-origin allow-forms allow-modals');
      frame.setAttribute('referrerpolicy', 'no-referrer');
      frame.title = mode === 'nextion'
        ? tr('updates.nextion.remotePortalTitle', 'Mise à jour du Nextion derrière Remote Display')
        : tr('updates.remote.portalTitle', 'Canal OTA du Remote Display');
      if (mode === 'firmware' || mode === 'nextion') {
        // A display:none iframe may be deferred by browsers. Keep the remote
        // upload bridge instantiated and eager, but invisible to the user.
        // Never expose the Remote Display configuration portal in Flow.io.
        frame.setAttribute('loading', 'eager');
        frame.style.position = 'absolute';
        frame.style.width = '1px';
        frame.style.height = '1px';
        frame.style.left = '-10000px';
        frame.style.top = '-10000px';
        frame.style.opacity = '0';
        frame.style.border = '0';
        frame.style.pointerEvents = 'none';
        frame.setAttribute('aria-hidden', 'true');
        frame.setAttribute('tabindex', '-1');
      }
      panel.appendChild(header);
      panel.appendChild(status);
      panel.appendChild(progressWrap);
      panel.appendChild(note);
      // The selected TFT is downloaded directly by the Remote Display.
      // Do not expose a manual file chooser or its configuration portal in Flow.io.
      panel.appendChild(frame);
      table.insertAdjacentElement('afterend', panel);
      const channel = remoteOtaNonce();
      remoteOtaMonitor = {
        panel, frame, origin: url.origin, channel, meter, percent, status, close,
        mode, entry: mode === 'nextion' ? tft : remoteFw,
        downloadStarted: false, bridgeSupported: false,
        handshakeTimer: null, handshakeFailed: false, finished: false,
        fallbackReason: ''
      };
      close.addEventListener('click', () => {
        if (close.disabled) return;
        if (remoteOtaMonitor && remoteOtaMonitor.panel === panel &&
            remoteOtaMonitor.handshakeTimer !== null) {
          clearTimeout(remoteOtaMonitor.handshakeTimer);
          remoteOtaMonitor.handshakeTimer = null;
        }
        frame.src = 'about:blank';
        panel.remove();
        if (remoteOtaMonitor && remoteOtaMonitor.panel === panel) remoteOtaMonitor = null;
      });
      if (mode === 'nextion') {
        // No iframe or browser cross-origin privilege check. Only the paired
        // Flow.io ESP32-S3 may POST to the remote TFT endpoint.
        void startRemoteNextionFirmwareTransfer(remoteOtaMonitor);
      } else {
        const target = new URL(url.href);
        target.searchParams.set('flowio_ota_embed', '1');
        target.hash = new URLSearchParams({
          parent_origin: window.location.origin,
          channel
        }).toString();
        frame.src = target.href;
        remoteOtaMonitor.status.textContent =
          tr('updates.remote.waitingForBridge', 'Connexion au canal OTA distant…');
        const pendingMonitor = remoteOtaMonitor;
        pendingMonitor.handshakeTimer = setTimeout(
          () => handleRemoteOtaHandshakeTimeout(pendingMonitor), 12000
        );
      }
      panel.scrollIntoView({ block: 'center', behavior: 'smooth' });
    }

    window.addEventListener('message', onRemoteOtaProgressMessage);

    function renderUpgradeCatalog(options) {
      // Remove any idle, previously opened remote updater if the paired ESP32
      // disappears. Never close an upload that may still be writing Flash.
      if (!remoteDisplayReady() && remoteOtaMonitor &&
          remoteOtaMonitor.mode === 'firmware' &&
          !remoteOtaMonitor.close.disabled) {
        remoteOtaMonitor.close.click();
      }
      const rows = buildUpgradeComponentRows();
      renderUpgradeTable(rows);
      if (options && options.error) {
        setUpgradeMessage(tr('updates.err.checkGeneric', 'Échec de la vérification.') + ' : ' + options.error);
      }
    }

    function resetUpgradeManifestSelections(text) {
      upgradeManifestState = { manifest: null, manifestUrl: '', baseUrl: '', nextion: null };
      setUpgradeCardsEmpty(text || tr('updates.empty', 'Cliquez sur « Vérifier les mises à jour ».'));
    }

    function confirmUpgradeLaunch(entry) {
      const version = String(entry && entry.version ? entry.version : 'x.x.x').trim() || 'x.x.x';
      const target = upgradeTargetLabel(entry && entry.target ? entry.target : '');
      if (entry && entry.recovery) {
        return confirm(
          tr('updates.nextion.confirmRecovery', 'Écran non détecté. Confirmer la mise à jour du modèle {model} vers la version {version} ? Vérifiez soigneusement le modèle sélectionné.')
            .replace('{model}', String(entry.compatibility || 'Nextion'))
            .replace('{version}', version)
        );
      }
      return confirm(
        tr('updates.confirmLaunch', 'Confirmer la mise à jour de {target} vers la version {version} ?')
          .replace('{target}', target)
          .replace('{version}', version)
      );
    }

    function confirmRebootLaunch(selectedAction) {
      const action = String(selectedAction || 'local');
      const messages = {
        local: tr('updates.confirmRebootLocal', 'Confirmer le redémarrage de flow.io ?'),
        nextion: tr('updates.confirmRebootNextion', 'Confirmer le redémarrage de Nextion ?'),
        factory_reset: tr('updates.confirmFactoryReset', 'Confirmer l\'initialisation usine de flow.io ? Cette action efface la configuration distante.')
      };
      return confirm(messages[action] || messages.local);
    }

    function populateUpgradeManifestSelections(data) {
      const manifest = data && data.manifest && typeof data.manifest === 'object' ? data.manifest : null;
      const manifestUrl = String(data && data.manifest_url ? data.manifest_url : '').trim();
      const nextion = data && data.nextion && typeof data.nextion === 'object' ? data.nextion : null;
      upgradeManifestState = {
        manifest: manifest,
        manifestUrl: manifestUrl,
        baseUrl: manifestBaseUrl(manifestUrl),
        nextion: nextion
      };
      if (nextion) {
        nextionDisplayDetected = nextion.display_detected === true;
        const detectedModel = String(nextion.model || '').trim();
        const detectedCompatibility = String(nextion.compatibility || '').trim();
        if (detectedModel) nextionDisplayModel = detectedModel;
        if (detectedCompatibility) nextionDisplayCompatibility = detectedCompatibility;
      }
      renderUpgradeCatalog();
    }

    function describeManifestUpdates(data) {
      const manifest = data && data.manifest && typeof data.manifest === 'object' ? data.manifest : null;
      if (!manifest) return 'Manifest indisponible.';
      const rows = buildUpgradeComponentRows();
      const available = rows
        .filter((row) => row.updateAvailable)
        .map((row) => row.title + ' ' + row.current.version + ' -> ' + row.available.version);
      const listed = rows
        .filter((row) => row.available.version && row.available.version !== '-')
        .map((row) => row.title + ' ' + row.available.version);
      if (available.length > 0) {
        return 'Mise(s) à jour disponible(s) : ' + available.join(', ') + '.';
      }
      if (listed.length > 0) {
        return 'Manifest vérifié. Versions disponibles : ' + listed.join(', ') + '.';
      }
      return 'Manifest vérifié, aucun firmware listé.';
    }

    async function checkFirmwareUpdates() {
      if (upgradeCheckPromise) return upgradeCheckPromise;
      const check = runFirmwareUpdatesCheck();
      upgradeCheckPromise = check;
      try {
        return await check;
      } finally {
        if (upgradeCheckPromise === check) upgradeCheckPromise = null;
      }
    }

    async function runFirmwareUpdatesCheck() {
      if (checkUpdatesBtn) {
        checkUpdatesBtn.disabled = true;
        checkUpdatesBtn.classList.add('is-pending');
      }
      try {
        setUpgradeCardsEmpty(tr('updates.checking', 'Vérification du manifest...'));
        setUpgradeMessage(tr('updates.checking', 'Vérification du manifest...'));
        const started = await fetchOkJson(
          '/api/fwupdate/check',
          { method: 'POST', cache: 'no-store' },
          'échec lancement vérification'
        );
        const requestId = Number(started && started.request_id);
        if (!Number.isFinite(requestId) || requestId <= 0) {
          throw new Error('identifiant de vérification invalide');
        }

        const maxPollAttempts = 215;
        let data = null;
        for (let attempt = 0; attempt < maxPollAttempts; ++attempt) {
          data = await fetchOkJson(
            '/api/fwupdate/check?request_id=' + encodeURIComponent(String(requestId)),
            { cache: 'no-store' },
            'échec vérification'
          );
          if (data && data.state === 'ready') break;
          if (!data || (data.state !== 'queued' && data.state !== 'downloading')) {
            throw new Error('état de vérification inattendu');
          }
          await waitMs(400);
        }
        if (!data || data.state !== 'ready') {
          throw new Error('délai de vérification du manifest dépassé');
        }
        populateUpgradeManifestSelections(data);
        setUpgradeMessage(describeManifestUpdates(data));
      } catch (err) {
        const errMsg = normalizeUpgradeHttpErrorMessage(String(err || ''), tr('updates.err.checkGeneric', 'Échec de la vérification.'));
        setUpgradeCardsError(errMsg);
        setUpgradeMessage(tr('updates.err.checkGeneric', 'Échec de la vérification.') + ' : ' + errMsg);
      } finally {
        if (checkUpdatesBtn) {
          checkUpdatesBtn.disabled = false;
          checkUpdatesBtn.classList.remove('is-pending');
        }
      }
    }

    async function refreshUpgradeStatus() {
      try {
        const status = await fetchOkJson('/api/fwupdate/status', { cache: 'no-store' }, 'échec lecture état');
        updateUpgradeView(status);
        return status;
      } catch (err) {
        const current = readUpgradeUiSession();
        const phase = String(current && current.phase ? current.phase : 'idle');
        if (current && (current.awaitingReconnect || phase === 'target' || phase === 'download' || phase === 'flash' || phase === 'reboot' || phase === 'reconnect')) {
          if (!current.awaitingReconnect) {
            updateUpgradeUiSession({
              phase: 'reconnect',
              detail: tr('updates.detail.awaitReconnect', 'Attente de Reconnection.'),
              awaitingReconnect: true,
              reconnectShown: true,
              reconnectProgress: Math.max(5, Number(current.reconnectProgress) || 0)
            });
          }
          enterUpgradeReconnectPhase();
          return;
        }
        setUpgradeMessage('Échec de lecture de l\'état : ' + err);
      }
    }

    async function startUpgrade(target, url, endpoint) {
      try {
        startUpgradeUiSession(target);
        startUpgradeStatusPolling(true);
        const selectedUrl = String(url || '').trim();
        if (!selectedUrl) {
          throw new Error('aucune image sélectionnée, lancez Vérifier');
        }
        const route = String(endpoint || endpointForUpgradeTarget(target)).trim();
        if (!route) {
          throw new Error('route de mise à jour indisponible');
        }
        const started = await fetchOkJson(route, createFormPostOptions({ url: selectedUrl }), 'échec démarrage');
        const operationId = Number(started && started.operation_id);
        if (!Number.isFinite(operationId) || operationId <= 0) {
          throw new Error('identifiant d’opération invalide');
        }
        updateUpgradeUiSession({ operationId: operationId });
        await refreshUpgradeStatus();
      } catch (err) {
        stopUpgradeReconnectFlow();
        updateUpgradeUiSession({
          phase: 'error',
          target: target,
          detail: 'Échec de la mise à jour : ' + err,
          backendProgress: 0,
          awaitingReconnect: false,
          reconnectShown: false,
          reconnectProgress: 0,
          failedStep: 'target'
        });
        setUpgradeMessage('Échec de la mise à jour : ' + err);
      }
    }

    async function readStoredReleaseZip(file) {
      const decoder = new TextDecoder('utf-8');
      const entries = new Map();
      let offset = 0;
      while (offset + 4 <= file.size) {
        const prefix = new DataView(await file.slice(offset, offset + 4).arrayBuffer());
        const signature = prefix.getUint32(0, true);
        if (signature === 0x02014b50 || signature === 0x06054b50) break;
        if (signature !== 0x04034b50 || offset + 30 > file.size) {
          throw new Error('structure ZIP invalide');
        }
        const header = new DataView(await file.slice(offset, offset + 30).arrayBuffer());
        const flags = header.getUint16(6, true);
        const method = header.getUint16(8, true);
        const compressedSize = header.getUint32(18, true);
        const uncompressedSize = header.getUint32(22, true);
        const nameLength = header.getUint16(26, true);
        const extraLength = header.getUint16(28, true);
        if ((flags & 0x0009) !== 0 || method !== 0 || compressedSize !== uncompressedSize) {
          throw new Error('le package ZIP doit être un package Flow.IO non compressé');
        }
        const nameStart = offset + 30;
        const dataStart = nameStart + nameLength + extraLength;
        const dataEnd = dataStart + compressedSize;
        if (dataEnd > file.size) throw new Error('entrée ZIP tronquée');
        const name = decoder.decode(await file.slice(nameStart, nameStart + nameLength).arrayBuffer());
        if (!name || entries.has(name)) throw new Error('entrée ZIP invalide ou dupliquée');
        entries.set(name, file.slice(dataStart, dataEnd, 'application/octet-stream'));
        offset = dataEnd;
      }
      const required = ['manifest.json', 'firmware.bin', 'spiffs.bin'];
      if (entries.size !== required.length || required.some((name) => !entries.has(name))) {
        throw new Error('le ZIP doit contenir uniquement manifest.json, firmware.bin et spiffs.bin');
      }
      return entries;
    }

    function uploadReleaseBlob(url, blob, onProgress) {
      return new Promise((resolve, reject) => {
        const request = new XMLHttpRequest();
        const startedAt = Date.now();
        let sentBytes = 0;
        let nextCheckpoint = 25;
        console.info('[OTA-ZIP-BROWSER] image_start', url, 'bytes=' + blob.size);
        request.open('POST', url, true);
        request.setRequestHeader('Content-Type', 'application/octet-stream');
        request.upload.onprogress = (event) => {
          sentBytes = event.loaded;
          if (event.lengthComputable && event.total > 0) {
            const percent = Math.round((event.loaded * 100) / event.total);
            if (percent >= nextCheckpoint || percent === 100) {
              console.info('[OTA-ZIP-BROWSER] upload_progress', url,
                           percent + '%', event.loaded + '/' + event.total,
                           'elapsed_ms=' + (Date.now() - startedAt));
              nextCheckpoint = (Math.floor(percent / 25) + 1) * 25;
            }
            if (typeof onProgress === 'function') onProgress(percent);
          }
        };
        request.onerror = () => {
          const detail = 'connexion interrompue pendant l’upload (HTTP ' +
            request.status + ', état ' + request.readyState +
            ', envoyés ' + sentBytes + '/' + blob.size +
            ', durée ' + (Date.now() - startedAt) + ' ms)';
          console.error('[OTA-ZIP-HTTP] ' + detail, url);
          reject(new Error(detail));
        };
        request.onabort = () => {
          console.error('[OTA-ZIP-BROWSER] xhr_abort', url,
                        'sent=' + sentBytes, 'elapsed_ms=' + (Date.now() - startedAt));
          reject(new Error('upload annulé par le navigateur après ' + sentBytes + ' octets'));
        };
        request.onloadend = () => {
          console.info('[OTA-ZIP-BROWSER] image_end', url, 'http=' + request.status,
                       'sent=' + sentBytes + '/' + blob.size,
                       'elapsed_ms=' + (Date.now() - startedAt));
        };
        request.onload = () => {
          let payload = null;
          try { payload = request.responseText ? JSON.parse(request.responseText) : null; } catch (_) {}
          if (request.status < 200 || request.status >= 300 || (payload && payload.ok === false)) {
            const detail = payload && payload.err ? (payload.err.msg || payload.err.code) : request.responseText;
            console.error('[OTA-ZIP-HTTP] refus du serveur', url,
                          'HTTP ' + request.status, detail);
            reject(new Error('HTTP ' + request.status + ' : ' + (detail || 'upload refusé')));
            return;
          }
          console.info('[OTA-ZIP-BROWSER] image_staged_response', url,
                       'http=' + request.status, 'elapsed_ms=' + (Date.now() - startedAt));
          resolve(payload || { ok: true });
        };
        request.send(blob);
      });
    }

    function setZipUiStage(stage, percent = 0) {
      // One 15-step journey for the ZIP only. Throttle browser writes to
      // 5% buckets: avoid loading AsyncTCP indirectly through WebSocket/UI.
      const clamped = Math.max(0, Math.min(100, Math.round(Number(percent) || 0)));
      const current = readUpgradeUiSession();
      const index = upgradePairedOtaStageIndex({
        target: 'release', phase: 'flash', otaBackendStage: stage
      });
      if (index === null) return;
      const previousIndex = Number(current && current.otaStageIndex) || 0;
      if (index < previousIndex) return; // never regress between two images
      const sameStage = current && current.otaBackendStage === stage;
      const previous = Math.max(0, Math.min(100, Number(current && current.otaBackendStepProgress) || 0));
      if (sameStage && Math.floor(previous / 5) === Math.floor(clamped / 5) &&
          (clamped !== 100 || previous === 100)) return;
      const definitions = upgradeStepDefinitions('release');
      const stageLabel = definitions[index].label;
      const moving = ['zip_spiffs_receive', 'zip_spiffs_flash', 'zip_spiffs_readback',
                      'zip_firmware_receive', 'zip_firmware_flash',
                      'zip_firmware_readback'].includes(stage);
      const detail = moving ? stageLabel + ' · ' + clamped + '%' : stageLabel;
      updateUpgradeUiSession({
        phase: stage.endsWith('_receive') || stage.includes('ram_verify') ? 'download' : 'flash',
        target: 'release',
        otaBackendStage: stage,
        otaBackendStepProgress: clamped,
        detail: detail
      });
    }

    async function waitForZipImageFlash(transactionId, target) {
      // HTTP 202 means staged + preverified; the fwupdate task completes
      // erasing/writing/validation asynchronously, without blocking AsyncTCP.
      const started = Date.now();
      const timeoutMs = 240000;
      let lastPercent = -1;
      let lastPhase = '';
      let consecutivePollErrors = 0;
      while (Date.now() - started < timeoutMs) {
        const query = '?transaction_id=' + encodeURIComponent(String(transactionId)) +
                      '&target=' + encodeURIComponent(target);
        let progress;
        try {
          progress = await fetchOkJson('/api/upgrade/image/status' + query,
                                        { method: 'GET', cache: 'no-store' },
                                        'échec de consultation de la programmation ZIP');
        } catch (err) {
          // A short Wi-Fi/HTTP interruption while Flash is busy is NOT an
          // indication that the image failed. Keep polling rather than
          // prematurely aborting a healthy asynchronous Flash operation.
          consecutivePollErrors++;
          if (consecutivePollErrors === 1 || consecutivePollErrors % 5 === 0) {
            console.warn('[OTA-ZIP-BROWSER] flash_poll_retry', target,
                         consecutivePollErrors, String(err));
          }
          if (consecutivePollErrors >= 20) {
            throw new Error('suivi de programmation ZIP indisponible après 20 essais : ' + err);
          }
          await new Promise(resolve => setTimeout(resolve, 750));
          continue;
        }
        consecutivePollErrors = 0;
        if (Number(progress.transaction_id) !== transactionId || progress.target !== target) {
          throw new Error('identifiant de transaction ZIP incorrect pendant la programmation');
        }
        if (!['queued', 'flashing', 'verifying', 'verified', 'error'].includes(progress.phase)) {
          throw new Error('état de programmation ZIP incohérent : ' + progress.phase);
        }
        if (progress.phase !== lastPhase || progress.progress !== lastPercent) {
          lastPhase = progress.phase;
          lastPercent = progress.progress;
          console.info('[OTA-ZIP-BROWSER] flash_state', target,
                       progress.phase, progress.progress + '%',
                       'elapsed_ms=' + (Date.now() - started));
        }
        const stem = target === 'spiffs' ? 'zip_spiffs_' : 'zip_firmware_';
        if (progress.phase === 'queued') setZipUiStage(stem + 'prepare', 0);
        if (progress.phase === 'flashing') setZipUiStage(stem + 'flash', progress.progress);
        if (progress.phase === 'verifying') setZipUiStage(stem + 'readback', progress.progress);
        if (progress.phase === 'verified') {
          setZipUiStage(stem + 'readback', 100);
          console.info('[OTA-ZIP-BROWSER] flash_verified', target,
                       'elapsed_ms=' + (Date.now() - started));
          return;
        }
        if (progress.phase === 'error') {
          throw new Error(progress.reason || 'échec programmation ZIP');
        }
        await new Promise(resolve => setTimeout(resolve, 750));
      }
      throw new Error('délai de programmation ZIP dépassé après 240 s');
    }

    async function installLocalRelease(file) {
      let transactionId = 0;
      if (localReleaseSelectBtn) localReleaseSelectBtn.disabled = true;
      try {
        const entries = await readStoredReleaseZip(file);
        const manifestText = await entries.get('manifest.json').text();
        const manifest = JSON.parse(manifestText);
        const firmware = entries.get('firmware.bin');
        const filesystem = entries.get('spiffs.bin');
        if (!manifest || manifest.format !== 1 || manifest.product !== 'Flow.IO' ||
            manifest.hardware !== 'WaveshareESP32S3' || !manifest.version ||
            !manifest.firmware || !manifest.filesystem ||
            manifest.firmware.file !== 'firmware.bin' || manifest.filesystem.file !== 'spiffs.bin' ||
            Number(manifest.firmware.size) !== firmware.size ||
            Number(manifest.filesystem.size) !== filesystem.size) {
          throw new Error('manifest de release incompatible');
        }
        const description = 'Flow.IO ' + manifest.version + '\nFirmware : ' + firmware.size +
          ' octets\nFilesystem : ' + filesystem.size + ' octets';
        if (localReleaseSummary) localReleaseSummary.textContent = description.replace(/\n/g, ' · ');
        if (!confirm(description + '\n\nInstaller cette release puis redémarrer ?')) return;
        console.info('[OTA-ZIP-BROWSER] manifest_accepted',
                     manifest.version, 'firmware=' + firmware.size,
                     'spiffs=' + filesystem.size);

        startUpgradeUiSession('release');
        setZipUiStage('zip_prepare', 100);
        updateUpgradeUiSession({
          releaseFilesystemTotal: Number(manifest.filesystem && manifest.filesystem.size) || 0,
          releaseFirmwareTotal: Number(manifest.firmware && manifest.firmware.size) || 0
        });
        setZipUiStage('zip_manifest', 0);
        const started = await fetchOkJson('/api/upgrade/begin', {
          method: 'POST',
          cache: 'no-store',
          headers: { 'Content-Type': 'application/json' },
          body: manifestText
        }, 'échec de préparation du package');
        transactionId = Number(started && started.transaction_id);
        if (!Number.isFinite(transactionId) || transactionId <= 0) {
          throw new Error('identifiant de transaction invalide');
        }
        const query = '?transaction_id=' + encodeURIComponent(String(transactionId));
        console.info('[OTA-ZIP-BROWSER] transaction_started', transactionId);
        // The ZIP transaction ID is not the persisted OTA operation ID.
        // Save the latter before the first image upload so the post-reboot
        // success receipt can be matched, including after a page reload.
        const beginStatus = await fetchUpgradeReconnectHeartbeat();
        const zipOperationId = Number(beginStatus && beginStatus.operation_id);
        if (!Number.isSafeInteger(zipOperationId) || zipOperationId <= 0 ||
            beginStatus.ok !== true || !beginStatus.busy) {
          throw new Error('identifiant de suivi OTA ZIP indisponible');
        }
        updateUpgradeUiSession({
          operationId: zipOperationId,
          bootId: Number(beginStatus.boot_id) || 0
        });
        console.info('[OTA-ZIP-BROWSER] operation_linked',
                     'txn=' + transactionId, 'op=' + zipOperationId);
        setZipUiStage('zip_manifest', 100);
        setZipUiStage('zip_spiffs_receive', 0);
        await uploadReleaseBlob('/api/upgrade/filesystem' + query, filesystem, (progress) => {
          if (progress < 100) setZipUiStage('zip_spiffs_receive', progress);
          else setZipUiStage('zip_spiffs_ram_verify', 0);
        });
        setZipUiStage('zip_spiffs_ram_verify', 100);
        await waitForZipImageFlash(transactionId, 'spiffs');
        console.info('[OTA-ZIP-BROWSER] filesystem_verified', transactionId);
        setZipUiStage('zip_firmware_receive', 0);
        await uploadReleaseBlob('/api/upgrade/firmware' + query, firmware, (progress) => {
          if (progress < 100) setZipUiStage('zip_firmware_receive', progress);
          else setZipUiStage('zip_firmware_ram_verify', 0);
        });
        setZipUiStage('zip_firmware_ram_verify', 100);
        await waitForZipImageFlash(transactionId, 'firmware');
        console.info('[OTA-ZIP-BROWSER] firmware_verified', transactionId);
        setZipUiStage('zip_activate', 0);
        await fetchOkJson('/api/upgrade/commit' + query,
                          { method: 'POST', cache: 'no-store' },
                          'échec de validation de la release');
        console.info('[OTA-ZIP-BROWSER] commit_accepted', transactionId);
        setZipUiStage('zip_activate', 100);
        transactionId = 0;
        updateUpgradeUiSession({
          phase: 'reboot',
          target: 'release',
          detail: 'Release installée. Flow.IO redémarre…',
          backendProgress: 100,
          awaitingReconnect: true
        });
        setUpgradeMessage('Release installée. Flow.IO redémarre…');
        enterUpgradeReconnectPhase();
      } catch (err) {
        console.error('[OTA-ZIP-HTTP] échec package local, transaction=' +
                      transactionId, err);
        if (transactionId > 0) {
          const abortStartedAt = Date.now();
          try {
            const abortReply = await fetch('/api/upgrade/abort?transaction_id=' +
                                           encodeURIComponent(String(transactionId)), {
              method: 'POST', cache: 'no-store'
            });
            console.warn('[OTA-ZIP-BROWSER] abort_response', transactionId,
                         'http=' + abortReply.status,
                         'elapsed_ms=' + (Date.now() - abortStartedAt));
          } catch (abortError) {
            console.error('[OTA-ZIP-BROWSER] abort_network_failure',
                          transactionId, abortError);
          }
        }
        updateUpgradeUiSession({ phase: 'error', target: 'release', detail: String(err) });
        setUpgradeMessage('Échec du package local : ' + err);
      } finally {
        if (localReleaseSelectBtn) localReleaseSelectBtn.disabled = false;
        if (localReleaseFileInput) localReleaseFileInput.value = '';
      }
    }

    async function onWifiPageShown() {
      if (!wifiConfigLoadedOnce) {
        wifiConfigLoadedOnce = true;
        await loadWifiConfig();
      }
      if (!wifiScanAutoRequested) {
        wifiScanAutoRequested = true;
        await refreshWifiScanStatus(true);
      } else {
        await refreshWifiScanStatus(false);
      }
    }

    async function onControlPageShown() {
      const shouldShowInitialTreeSkeleton = !flowCfgLoadedOnce;
      if (shouldShowInitialTreeSkeleton) {
        beginFlowCfgLoading('Chargement de la configuration distante...', { tree: true, detail: false });
      }
      try {
        await ensureFlowCfgLoaded(false);
        // Module loading already resolves docs and renders the current fields.
        // Only retry translations if they were unavailable (or locale changed).
        if (flowCfgDocsLoaded && flowCfgDocI18nLocale !== normalizeWebUiLocale(webUiLocale)) {
          await refreshCfgDocLocaleRuntime(false);
        }
      } finally {
        if (shouldShowInitialTreeSkeleton) {
          endFlowCfgLoading({ tree: true, detail: false });
        }
      }
    }

    async function onCalibrationPageShown() {
      if (!calibrationLoadedOnce) {
        calibrationLoadedOnce = true;
        await loadCalibrationSensorConfig(true);
        return;
      }
      if (!calibrationContext || !calibrationContext.ioModule) {
        await loadCalibrationSensorConfig(false);
      }
    }

    function fmtFlowStatusVal(v) {
      if (v === null || typeof v === 'undefined') return '-';
      if (typeof v === 'string') {
        const trimmed = v.trim();
        if (!trimmed || /^__FLOW_[A-Z0-9_]+__$/.test(trimmed)) return '-';
        return trimmed;
      }
      return String(v);
    }

    function flowTimeSourceLabel(src) {
      const key = String(src || '').trim().toLowerCase();
      if (key === 'ntp') return 'NTP';
      if (key === 'internal_rtc') return 'RTC';
      if (key === 'manual') return 'manuel';
      return '';
    }

    function flowTimeQualityLabel(quality) {
      const key = String(quality || '').trim().toLowerCase();
      if (key === 'ntp_synced') return 'NTP';
      if (key === 'rtc_trusted') return currentWebLocaleTag().toLowerCase().startsWith('en') ? 'RTC' : 'RTC';
      if (key === 'manual') return currentWebLocaleTag().toLowerCase().startsWith('en') ? 'manual' : 'manuel';
      if (key === 'rtc_untrusted') return 'RTC?';
      if (key === 'invalid') return '';
      return '';
    }

    function flowTimeIsReady(time) {
      if (!time || typeof time !== 'object') return false;
      return !!time.rdy || !!flowTimeQualityLabel(time.qlt) || !!flowTimeSourceLabel(time.src);
    }

    function flowTimeHeaderLabel(time) {
      if (!time || typeof time !== 'object') return '';
      const quality = flowTimeQualityLabel(time.qlt);
      if (quality) return quality;
      const source = flowTimeSourceLabel(time.src);
      if (source) return source;
      return flowTimeIsReady(time) ? tr('info.state.synced', 'Synchronisée') : tr('info.state.unsynced', 'Non synchronisée');
    }

    function flowTimeStatusLabel(time) {
      if (!time || typeof time !== 'object') return '';
      if (!flowTimeIsReady(time)) return tr('info.state.unsynced', 'Non synchronisée');
      const source = flowTimeQualityLabel(time.qlt) || flowTimeSourceLabel(time.src);
      return source
        ? tr('info.state.synced', 'Synchronisée') + ' (' + source + ')'
        : tr('info.state.synced', 'Synchronisée');
    }

    function fmtFlowCount(v) {
      const n = Number(v);
      return Number.isFinite(n) ? String(Math.max(0, Math.round(n))) : '-';
    }

    function buildFlowStatusBoolIcon(v) {
      const ok = !!v;
      const span = document.createElement('span');
      span.className = ok ? 'status-bool is-true' : 'status-bool is-false';
      span.setAttribute('role', 'img');
      span.setAttribute('aria-label', ok ? 'OK' : 'NOK');
      span.title = ok ? 'OK' : 'NOK';
      span.textContent = ok ? 'OK' : 'KO';
      return span;
    }

    function buildFlowStatusReadonlySwitch(v) {
      const on = !!v;
      const sw = document.createElement('span');
      sw.className = 'md3-switch status-toggle-readonly';
      sw.setAttribute('role', 'img');
      sw.setAttribute('aria-label', on ? 'Actif' : 'Inactif');
      sw.title = on ? 'Actif' : 'Inactif';

      const input = document.createElement('input');
      input.type = 'checkbox';
      input.checked = on;
      input.disabled = true;
      input.tabIndex = -1;
      input.setAttribute('aria-hidden', 'true');

      const track = document.createElement('span');
      track.className = 'md3-track';

      const thumb = document.createElement('span');
      thumb.className = 'md3-thumb';

      sw.appendChild(input);
      sw.appendChild(track);
      sw.appendChild(thumb);
      return sw;
    }

    function buildFlowReadonlyStateTile(label, value, options) {
      const stateKnown = typeof value === 'boolean';
      const opts = options && typeof options === 'object' ? options : {};
      const activeText = typeof opts.activeText === 'string' && opts.activeText.trim()
        ? opts.activeText.trim()
        : 'Actif';
      const inactiveText = typeof opts.inactiveText === 'string' && opts.inactiveText.trim()
        ? opts.inactiveText.trim()
        : 'Inactif';
      const unknownText = typeof opts.unknownText === 'string' && opts.unknownText.trim()
        ? opts.unknownText.trim()
        : 'Indisponible';

      const tile = document.createElement('div');
      tile.className = 'status-state-tile ' + (stateKnown ? (value ? 'is-true' : 'is-false') : 'is-empty');
      tile.setAttribute('role', 'img');
      tile.setAttribute(
        'aria-label',
        label + ' : ' + (stateKnown ? (value ? activeText : inactiveText) : unknownText)
      );

      const title = document.createElement('div');
      title.className = 'status-state-title';
      title.textContent = label;
      tile.appendChild(title);

      const state = document.createElement('div');
      state.className = 'status-state-value';

      const dot = document.createElement('span');
      dot.className = 'status-state-dot';
      state.appendChild(dot);

      const text = document.createElement('span');
      text.textContent = stateKnown ? (value ? activeText : inactiveText) : unknownText;
      state.appendChild(text);

      tile.appendChild(state);
      return tile;
    }

    function buildFlowReadonlyStateGrid(items) {
      return buildNodeGrid('status-state-grid', items);
    }

    function fmtFlowUptime(ms) {
      if (!Number.isFinite(ms) || ms < 0) return '-';
      const sec = Math.floor(ms / 1000);
      if (sec < 60) return sec + (sec > 1 ? ' secondes' : ' seconde');
      const min = Math.floor(sec / 60);
      if (min < 60) return min + (min > 1 ? ' minutes' : ' minute');
      const hours = Math.floor(min / 60);
      if (hours < 24) return hours + (hours > 1 ? ' heures' : ' heure');
      const days = Math.floor(hours / 24);
      if (days < 30) return days + (days > 1 ? ' jours' : ' jour');
      const months = Math.floor(days / 30);
      return months + (months > 1 ? ' mois' : ' mois');
    }

    function fmtFlowRelativeAge(ms) {
      if (!Number.isFinite(ms) || ms < 0) return '-';
      const sec = Math.floor(ms / 1000);
      if (sec < 60) return sec + ' s';
      const min = Math.floor(sec / 60);
      if (min < 60) return min + ' min';
      const hours = Math.floor(min / 60);
      if (hours < 24) return hours + ' h';
      const days = Math.floor(hours / 24);
      if (days < 30) return days + ' j';
      const months = Math.floor(days / 30);
      return months + ' mois';
    }

    function fmtFlowBytes(bytes) {
      const n = Number(bytes);
      if (!Number.isFinite(n) || n < 0) return '-';
      if (n < 1024) return Math.round(n) + ' B';
      if (n < (1024 * 1024)) return Math.round(n / 1024) + ' kB';
      return (n / (1024 * 1024)).toFixed(1) + ' MB';
    }

    function fmtFlowFixed(value, decimals, unit) {
      if (value === null || typeof value === 'undefined') return '-';
      if (typeof value === 'string' && value.trim().length === 0) return '-';
      const n = Number(value);
      if (!Number.isFinite(n)) return '-';
      const rendered = decimals > 0 ? n.toFixed(decimals) : String(Math.round(n));
      return unit ? (rendered + ' ' + unit) : rendered;
    }

    function clampFlowValue(v, min, max) {
      if (v < min) return min;
      if (v > max) return max;
      return v;
    }

    function rssiToPercent(rssi) {
      const n = Number(rssi);
      if (!Number.isFinite(n)) return null;
      const bounded = clampFlowValue(n, -95, -50);
      return Math.round(((bounded + 95) / 45) * 100);
    }

    function describeFlowRssi(percent) {
      if (!Number.isFinite(percent)) return 'Indisponible';
      if (percent >= 75) return 'Tres bon';
      if (percent >= 55) return 'Bon';
      if (percent >= 35) return 'Correct';
      return 'Faible';
    }

    function buildFlowRssiGauge(rssi, hasRssi) {
      const wrapper = document.createElement('div');
      wrapper.className = 'status-gauge' + (hasRssi ? '' : ' is-empty');

      const label = document.createElement('span');
      label.className = 'status-gauge-label';

      const track = document.createElement('span');
      track.className = 'status-gauge-track';
      const fill = document.createElement('span');
      fill.className = 'status-gauge-fill';

      if (hasRssi) {
        const percent = rssiToPercent(rssi);
        fill.style.width = (percent === null ? 0 : percent) + '%';
        label.textContent = describeFlowRssi(percent) + ' (' + fmtFlowStatusVal(rssi) + ' dBm)';
      } else {
        fill.style.width = '0%';
        label.textContent = 'Signal indisponible';
      }

      track.appendChild(fill);
      wrapper.appendChild(track);
      wrapper.appendChild(label);
      return wrapper;
    }

    function fmtFlowGaugeNumber(value, decimals) {
      const n = Number(value);
      if (!Number.isFinite(n)) return '-';
      return decimals > 0 ? n.toFixed(decimals) : String(Math.round(n));
    }

    function createFlowFiveZoneBands(config) {
      const min = Number.isFinite(Number(config && config.min)) ? Number(config.min) : -Number.MAX_VALUE;
      const max = Number.isFinite(Number(config && config.max)) ? Number(config.max) : Number.MAX_VALUE;
      const criticalLowEnd = Number(config && config.criticalLowEnd);
      const warningLowEnd = Number(config && config.warningLowEnd);
      const warningHighStart = Number(config && config.warningHighStart);
      const criticalHighStart = Number(config && config.criticalHighStart);

      if (
        !Number.isFinite(min) ||
        !Number.isFinite(max) ||
        !Number.isFinite(criticalLowEnd) ||
        !Number.isFinite(warningLowEnd) ||
        !Number.isFinite(warningHighStart) ||
        !Number.isFinite(criticalHighStart)
      ) {
        return [];
      }

      if (
        !(min < criticalLowEnd) ||
        !(criticalLowEnd < warningLowEnd) ||
        !(warningLowEnd < warningHighStart) ||
        !(warningHighStart < criticalHighStart) ||
        !(criticalHighStart < max)
      ) {
        return [];
      }

      return [
        { from: min, to: criticalLowEnd, color: config.criticalLowColor || '#D14C66' },
        { from: criticalLowEnd, to: warningLowEnd, color: config.warningLowColor || '#F0B255' },
        { from: warningLowEnd, to: warningHighStart, color: config.okColor || '#2F9E68' },
        { from: warningHighStart, to: criticalHighStart, color: config.warningHighColor || '#F0B255' },
        { from: criticalHighStart, to: max, color: config.criticalHighColor || '#D14C66' }
      ];
    }

    function resolveFlowGaugeValueColor(value, bands) {
      const numericValue = Number(value);
      if (!Number.isFinite(numericValue)) return '#102B4C';
      if (!Array.isArray(bands) || bands.length === 0) return '#102B4C';
      const minBound = Number(bands[0].from);
      const maxBound = Number(bands[bands.length - 1].to);
      const clampedValue = (
        Number.isFinite(minBound) &&
        Number.isFinite(maxBound) &&
        maxBound > minBound
      ) ? clampFlowValue(numericValue, minBound, maxBound) : numericValue;
      for (let i = 0; i < bands.length; ++i) {
        const band = bands[i];
        const from = Number(band.from);
        const to = Number(band.to);
        if (!Number.isFinite(from) || !Number.isFinite(to)) continue;
        if (clampedValue >= from && clampedValue <= to) {
          return band.color || '#102B4C';
        }
      }
      return '#102B4C';
    }

    function buildFlowThresholdValueNode(config) {
      const value = Number(config && config.value);
      const hasValue = Number.isFinite(value);
      const min = Number(config && config.min);
      const max = Number(config && config.max);
      const unit = typeof (config && config.unit) === 'string' ? config.unit.trim() : '';
      const decimals = Math.max(0, Number(config && config.decimals) || 0);
      const bands = Array.isArray(config && config.bands) ? config.bands : [];

      const node = document.createElement('span');
      node.className = 'status-threshold-value' + (hasValue ? '' : ' is-empty');
      if (!hasValue) {
        node.textContent = 'Indisponible';
        return node;
      }
      const text = fmtFlowGaugeNumber(value, decimals);
      node.textContent = unit ? (text + ' ' + unit) : text;

      const activeBands = (Number.isFinite(min) && Number.isFinite(max) && max > min)
        ? bands
            .map((band) => ({
              from: clampFlowValue(Number(band.from), min, max),
              to: clampFlowValue(Number(band.to), min, max),
              color: band.color || '#102B4C'
            }))
            .filter((band) => Number.isFinite(band.from) && Number.isFinite(band.to) && band.to > band.from)
        : [];
      const color = resolveFlowGaugeValueColor(value, activeBands);
      if (color) node.style.color = color;
      return node;
    }

    function appendFlowStatusRow(kv, label, value) {
      const line = document.createElement('div');
      const key = document.createElement('span');
      key.textContent = label;
      const renderedValue = document.createElement('b');
      if (value && typeof value === 'object' && typeof value.nodeType === 'number') {
        renderedValue.appendChild(value);
      } else {
        renderedValue.textContent = fmtFlowStatusVal(value);
      }
      line.appendChild(key);
      line.appendChild(renderedValue);
      kv.appendChild(line);
    }

    function createFlowLiveValue(kind, initialMs, nowMs) {
      const node = document.createElement('span');
      node.dataset.flowLive = kind;
      node.dataset.baseMs = String(Number(initialMs) || 0);
      node.dataset.baseNow = String(Number(nowMs) || Date.now());
      updateFlowLiveValue(node, Date.now());
      return node;
    }

    function updateFlowLiveValue(node, nowMs) {
      if (!node) return;
      const kind = String(node.dataset.flowLive || '');
      if (kind !== 'uptime') return;
      const baseMs = Number(node.dataset.baseMs) || 0;
      const baseNow = Number(node.dataset.baseNow) || nowMs;
      const value = baseMs + Math.max(0, nowMs - baseNow);
      node.textContent = formatRuntimeDurationMs(value);
    }

    function refreshFlowStatusLiveValues() {
      if (!isPageActive('page-status') || !flowStatusGrid) return;
      const nowMs = Date.now();
      flowStatusGrid.querySelectorAll('[data-flow-live]').forEach((node) => updateFlowLiveValue(node, nowMs));
    }

    function ensureFlowStatusLiveTimer() {
      if (flowStatusLiveTimer) return;
      flowStatusLiveTimer = setInterval(() => {
        refreshFlowStatusLiveValues();
      }, 1000);
    }

    function buildFlowStatusCardIcon(iconKey, ok, label) {
      const iconText = {
        wifi: 'wifi',
        ethernet: 'settings_ethernet',
        system: 'SYS',
        mqtt: 'MQ',
        pool: 'PL',
        pump: 'PP'
      };
      const span = document.createElement('span');
      span.className = ok ? 'status-card-icon is-true' : 'status-card-icon is-false';
      if (iconKey === 'wifi' || iconKey === 'ethernet') {
        span.classList.add('status-card-icon-msr');
      }
      span.setAttribute('role', 'img');
      span.setAttribute('aria-label', label || (ok ? 'OK' : 'NOK'));
      span.title = label || (ok ? 'OK' : 'NOK');
      span.textContent = iconText[iconKey] || iconText.system;
      return span;
    }

    function buildMqttStatsStrip(items) {
      const wrapper = document.createElement('div');
      wrapper.className = 'status-mqtt-strip';
      (items || []).forEach((item) => {
        const numericValue = Number(item ? item.value : null);
        const hasIssue = Number.isFinite(numericValue) && numericValue > 0;
        const cell = document.createElement('div');
        cell.className = 'status-mqtt-metric ' + (hasIssue ? 'is-alert' : 'is-ok');
        if (item && typeof item.title === 'string' && item.title.trim()) {
          cell.title = item.title.trim() + ' : ' + fmtFlowCount(item.value);
          cell.setAttribute('aria-label', cell.title);
        }

        const label = document.createElement('span');
        label.className = 'status-mqtt-metric-label';
        label.textContent = String(item && item.label ? item.label : '').slice(0, 1) || '-';

        const value = document.createElement('strong');
        value.className = 'status-mqtt-metric-value';
        value.textContent = fmtFlowCount(item ? item.value : null);

        cell.appendChild(label);
        cell.appendChild(value);
        wrapper.appendChild(cell);
      });
      return wrapper;
    }

    function normalizeIpValue(ip) {
      if (typeof ip === 'string') {
        const trimmed = ip.trim();
        return trimmed || '-';
      }
      if (Array.isArray(ip)) {
        return ip.map((part) => String(part)).join('.') || '-';
      }
      if (ip && typeof ip === 'object') {
        const keys = Object.keys(ip).sort((a, b) => Number(a) - Number(b));
        if (keys.length > 0) {
          return keys.map((key) => String(ip[key])).join('.') || '-';
        }
      }
      if (typeof ip === 'number' && Number.isFinite(ip)) {
        return String(ip);
      }
      return '-';
    }

    function buildFlowStatusFromDomains(domainData) {
      const merged = { ok: true };
      let anyDomainOk = false;

      const system = domainData.system;
      if (system && system.ok === true) {
        anyDomainOk = true;
        merged.fw = system.fw || '';
        merged.upms = system.upms ?? 0;
        merged.heap = (system.heap && typeof system.heap === 'object') ? system.heap : {};
        if (system.time && typeof system.time === 'object') {
          merged.time = system.time;
        }
      }

      const wifi = domainData.wifi;
      if (wifi && wifi.ok === true && wifi.wifi && typeof wifi.wifi === 'object') {
        anyDomainOk = true;
        merged.wifi = Object.assign({}, wifi.wifi, { ip: normalizeIpValue(wifi.wifi.ip) });
      }

      const mqtt = domainData.mqtt;
      if (mqtt && mqtt.ok === true && mqtt.mqtt && typeof mqtt.mqtt === 'object') {
        anyDomainOk = true;
        merged.mqtt = mqtt.mqtt;
      }

      const pool = domainData.pool;
      if (pool && pool.ok === true && pool.pool && typeof pool.pool === 'object') {
        anyDomainOk = true;
        merged.pool = pool.pool;
      }

      const i2c = domainData.i2c;
      if (i2c && i2c.ok === true && i2c.i2c && typeof i2c.i2c === 'object') {
        anyDomainOk = true;
        merged.i2c = i2c.i2c;
      }

      return anyDomainOk ? merged : null;
    }

    function getCachedFlowStatusData() {
      const domainData = {};
      flowStatusDomainKeys.forEach((domainKey) => {
        domainData[domainKey] = flowStatusDomainCache[domainKey].data;
      });
      return buildFlowStatusFromDomains(domainData);
    }

    function isFlowStatusDomainCacheValid(domainKey, nowMs) {
      const cacheEntry = flowStatusDomainCache[domainKey];
      if (!cacheEntry || !cacheEntry.data) return false;
      const now = Number.isFinite(nowMs) ? nowMs : Date.now();
      return (now - cacheEntry.fetchedAt) < flowStatusDomainTtlMs;
    }

    function cacheFlowStatusFromAggregate(data, fetchedAtMs) {
      if (!data || typeof data !== 'object') return;
      const stamp = Number.isFinite(fetchedAtMs) ? fetchedAtMs : Date.now();

      if (
        (typeof data.fw === 'string' && data.fw.length > 0) ||
        typeof data.upms !== 'undefined' ||
        (data.heap && typeof data.heap === 'object')
      ) {
        flowStatusDomainCache.system.data = {
          ok: true,
          devicename: data.devicename || '',
          fw: data.fw || '',
          upms: data.upms ?? 0,
          heap: (data.heap && typeof data.heap === 'object') ? data.heap : {}
        };
        flowStatusDomainCache.system.fetchedAt = stamp;
      }

      if (data.wifi && typeof data.wifi === 'object') {
        const wifiData = Object.assign({}, data.wifi, { ip: normalizeIpValue(data.wifi.ip) });
        const wifiMac = normalizeInfoMac(wifiData.mac);
        if (wifiMac !== '-') infoLastMac = wifiMac;
        flowStatusDomainCache.wifi.data = { ok: true, wifi: wifiData };
        flowStatusDomainCache.wifi.fetchedAt = stamp;
      }

      if (data.mqtt && typeof data.mqtt === 'object') {
        flowStatusDomainCache.mqtt.data = { ok: true, mqtt: data.mqtt };
        flowStatusDomainCache.mqtt.fetchedAt = stamp;
      }

      if (data.pool && typeof data.pool === 'object') {
        flowStatusDomainCache.pool.data = { ok: true, pool: data.pool };
        flowStatusDomainCache.pool.fetchedAt = stamp;
      }

      if (data.i2c && typeof data.i2c === 'object') {
        flowStatusDomainCache.i2c.data = { ok: true, i2c: data.i2c };
        flowStatusDomainCache.i2c.fetchedAt = stamp;
      }

      if (data.time && typeof data.time === 'object') {
        const systemData = flowStatusDomainCache.system.data && typeof flowStatusDomainCache.system.data === 'object'
          ? flowStatusDomainCache.system.data
          : { ok: true };
        systemData.time = data.time;
        flowStatusDomainCache.system.data = systemData;
        flowStatusDomainCache.system.fetchedAt = stamp;
      }
    }

    async function fetchFlowStatusAggregate(forceRefresh, sourceTag) {
      // Legacy path kept for compatibility. Info page no longer uses aggregate.
      // Dashboard status is built from per-domain calls.
      flowStatusDebugLog('aggregate fetch path disabled', {
        force: !!forceRefresh,
        src: String(sourceTag || '').trim() || 'unknown'
      });
      throw new Error('aggregate flow status disabled');
    }

    async function fetchFlowStatusDomain(domainKey, forceRefresh, sourceTag) {
      const cacheEntry = flowStatusDomainCache[domainKey];
      const now = Date.now();
      const cacheValid = isFlowStatusDomainCacheValid(domainKey, now);
      if (!forceRefresh && cacheValid) {
        return cacheEntry.data;
      }

      try {
        const src = String(sourceTag || '').trim().toLowerCase();
        let endpoint = '/api/flow/status/domain?d=' + encodeURIComponent(domainKey);
        if (src) {
          endpoint += '&src=' + encodeURIComponent(src);
        }
        const { res, data } = await fetchJsonResponse(
          endpoint,
          { cache: 'no-store' },
          fetchFlowRemoteQueued
        );
        if (!data || typeof data !== 'object') {
          throw new Error('statut ' + domainKey + ' invalide');
        }
        // For per-domain runtime fetches, keep structured `ok:false` payloads
        // as valid responses so Info cards can show unavailable state cleanly.
        if (!res.ok) {
          const fallback = extractApiErrorMessage(data, 'statut ' + domainKey + ' indisponible');
          throw new Error(fallback);
        }
        if (data.ok !== true) {
          flowStatusDebugLog('domain fetch returned ok=false', {
            domain: domainKey,
            src: src || 'unknown',
            status: res.status,
            err: data && data.err ? data.err : null,
            body: data || null
          });
        }
        cacheEntry.data = data;
        cacheEntry.fetchedAt = Date.now();
        return data;
      } catch (err) {
        if (cacheEntry.data) {
          return cacheEntry.data;
        }
        throw err;
      }
    }

    function appendFlowStatusCard(config) {
      const card = document.createElement('div');
      card.className = 'status-card';
      if (config.cardClass) {
        card.classList.add(config.cardClass);
      }

      const head = document.createElement('div');
      head.className = 'status-card-head';
      const titleBlock = document.createElement('div');

      const heading = document.createElement('h3');
      heading.textContent = config.title;
      titleBlock.appendChild(heading);

      if (config.summary) {
        const summary = document.createElement('p');
        summary.className = 'status-card-summary';
        summary.textContent = config.summary;
        titleBlock.appendChild(summary);
      }

      head.appendChild(titleBlock);
      head.appendChild(buildFlowStatusCardIcon(config.icon, !!config.ok, config.iconLabel));
      card.appendChild(head);

      const rows = Array.isArray(config.rows) ? config.rows : [];
      if (rows.length > 0) {
        const kv = document.createElement('div');
        kv.className = 'status-kv';
        rows.forEach((row) => appendFlowStatusRow(kv, row[0], row[1]));
        card.appendChild(kv);
      }
      (config.extras || []).forEach((extra) => {
        if (!extra || typeof extra.nodeType !== 'number') return;
        card.appendChild(extra);
      });
      flowStatusGrid.appendChild(card);
    }

    function createSkeletonLine(className, widthPercent) {
      const line = document.createElement('div');
      line.className = className ? ('skeleton-line ' + className) : 'skeleton-line';
      if (Number.isFinite(widthPercent) && widthPercent > 0) {
        line.style.width = widthPercent + '%';
      }
      return line;
    }

    function appendFlowStatusSkeletonCard() {
      const card = document.createElement('div');
      card.className = 'status-card status-card-skeleton';
      const title = createSkeletonLine('skeleton-title', 46);
      card.appendChild(title);

      const kv = document.createElement('div');
      kv.className = 'status-kv';
      const widths = [
        [44, 24],
        [40, 30],
        [35, 20],
        [48, 26]
      ];
      widths.forEach((pair) => {
        const row = document.createElement('div');
        row.appendChild(createSkeletonLine('skeleton-key', pair[0]));
        row.appendChild(createSkeletonLine('skeleton-value', pair[1]));
        kv.appendChild(row);
      });
      card.appendChild(kv);
      flowStatusGrid.appendChild(card);
    }

    function renderFlowStatusSkeleton() {
      flowStatusChip.textContent = 'chargement...';
      flowStatusGrid.innerHTML = '';
      for (let i = 0; i < 6; ++i) {
        appendFlowStatusSkeletonCard();
      }
      flowStatusRaw.hidden = true;
      flowStatusRaw.classList.remove('is-skeleton');
      flowStatusRaw.innerHTML = '';
    }

    function renderFlowStatus(data) {
      const wifi = (data && typeof data.wifi === 'object') ? data.wifi : {};
      const mqtt = (data && typeof data.mqtt === 'object') ? data.mqtt : {};
      const pool = (data && typeof data.pool === 'object') ? data.pool : {};
      const time = (data && typeof data.time === 'object') ? data.time : {};
      const heap = (data && data.heap && typeof data.heap === 'object') ? data.heap : {};
      const i2c = (data && data.i2c && typeof data.i2c === 'object') ? data.i2c : {};
      const firmware = fmtFlowStatusVal(data.fw);
      window.__flowIoFirmwareVersion = firmware;
      const uptimeMs = Number(data.upms) || 0;
      const wifiReady = !!wifi.rdy;
      const wifiIp = normalizeIpValue(wifi.ip);
      const wifiHasRssi = !!wifi.hrss;
      const wifiRssi = wifi.rssi ?? '-';
      const networkType = effectiveNetworkType(wifi, true);
      const networkIsEthernet = networkType === 'ethernet';
      const mqttReady = !!mqtt.rdy;
      if (data && Object.prototype.hasOwnProperty.call(data, 'time')) {
        currentFlowTimeSourceLabel = flowTimeHeaderLabel(time);
      }
      refreshAppHeaderClock();
      const mqttServer = fmtFlowStatusVal(mqtt.srv);
      const mqttRxDrop = mqtt.rxdrp ?? 0;
      const mqttParseFail = mqtt.prsf ?? 0;
      const mqttHandlerFail = mqtt.hndf ?? 0;
      const mqttOversizeDrop = mqtt.ovr ?? 0;
      const i2cLinkOk = !!i2c.lnk;
      const mqttIssueCount = (Number(mqttRxDrop) || 0) +
        (Number(mqttParseFail) || 0) +
        (Number(mqttHandlerFail) || 0) +
        (Number(mqttOversizeDrop) || 0);
      const waterTemp = pool.wat;
      const airTemp = pool.air;
      const phValue = pool.ph;
      const orpValue = pool.orp;
      const hasPoolModes = !!pool.has;
      const autoModeOn = hasPoolModes ? !!pool.auto : null;
      const winterModeOn = hasPoolModes ? !!pool.wint : null;
      const filtrationOn = (typeof pool.fil === 'boolean') ? pool.fil : null;
      const poolMetricsReady =
        Number.isFinite(Number(waterTemp)) ||
        Number.isFinite(Number(airTemp)) ||
        Number.isFinite(Number(phValue)) ||
        Number.isFinite(Number(orpValue));
      const poolStatesReady =
        typeof autoModeOn === 'boolean' ||
        typeof filtrationOn === 'boolean' ||
        typeof winterModeOn === 'boolean';
      const heapFree = ('free' in heap) ? heap.free : null;
      const heapMin = ('min_free' in heap) ? heap.min_free : null;
      const systemReady = firmware !== '-' || uptimeMs > 0 || heapFree !== null;
      const localHeapFree = ('free' in localHeap) ? localHeap.free : null;
      const localHeapMin = ('min_free' in localHeap) ? localHeap.min_free : null;
      const localReady =
        localFirmwareVersion !== '-' ||
        localUptimeMs > 0 ||
        localHeapFree !== null;
      const displayRange = (id) => {
        const configured = dataValueCatalog.find(item => Number(item.id) === id);
        if (!configured || configured.has_display_range !== true) return null;
        return { min: Number(configured.display_min), max: Number(configured.display_max) };
      };
      const waterRange = displayRange(dataValueIds.waterTemperature);
      const airRange = displayRange(dataValueIds.airTemperature);
      const phRange = displayRange(dataValueIds.ph);
      const orpRange = displayRange(dataValueIds.orp);
      const poolMetricRows = [
        [
          'Temperature eau',
          buildFlowThresholdValueNode({
            value: waterTemp,
            min: waterRange ? waterRange.min : Number.NaN,
            max: waterRange ? waterRange.max : Number.NaN,
            unit: '°C',
            decimals: 1,
            bands: createFlowFiveZoneBands({
              criticalLowEnd: 8,
              warningLowEnd: 14,
              warningHighStart: 30,
              criticalHighStart: 34
            })
          })
        ],
        [
          'Temperature air',
          buildFlowThresholdValueNode({
            value: airTemp,
            min: airRange ? airRange.min : Number.NaN,
            max: airRange ? airRange.max : Number.NaN,
            unit: '°C',
            decimals: 1,
            bands: createFlowFiveZoneBands({
              criticalLowEnd: 0,
              warningLowEnd: 8,
              warningHighStart: 28,
              criticalHighStart: 35
            })
          })
        ],
        [
          'pH',
          buildFlowThresholdValueNode({
            value: phValue,
            min: phRange ? phRange.min : Number.NaN,
            max: phRange ? phRange.max : Number.NaN,
            decimals: 2,
            bands: createFlowFiveZoneBands({
              criticalLowEnd: 6.8,
              warningLowEnd: 7.0,
              warningHighStart: 7.6,
              criticalHighStart: 7.8
            })
          })
        ],
        [
          'ORP',
          buildFlowThresholdValueNode({
            value: orpValue,
            min: orpRange ? orpRange.min : Number.NaN,
            max: orpRange ? orpRange.max : Number.NaN,
            unit: 'mV',
            decimals: 0,
            bands: createFlowFiveZoneBands({
              criticalLowEnd: 500,
              warningLowEnd: 620,
              warningHighStart: 760,
              criticalHighStart: 820
            })
          })
        ]
      ];
      const poolStateGrid = buildFlowReadonlyStateGrid([
        buildFlowReadonlyStateTile('Mode auto', autoModeOn, {
          activeText: 'Actif',
          inactiveText: 'Manuel'
        }),
        buildFlowReadonlyStateTile('Filtration', filtrationOn, {
          activeText: 'En marche',
          inactiveText: 'Arret'
        }),
        buildFlowReadonlyStateTile('Hivernage', winterModeOn, {
          activeText: 'Actif',
          inactiveText: 'Arret'
        })
      ]);

      flowStatusGrid.innerHTML = '';
      const networkRows = [
        [tr('info.row.ip', 'Adresse IP'), wifiIp],
        [tr('info.row.networkType', 'Type réseau'), formatInfoNetworkType(networkType)]
      ];
      if (!networkIsEthernet) {
        networkRows.push([tr('info.row.signal', 'Signal'), buildFlowRssiGauge(wifiRssi, wifiHasRssi)]);
      }
      appendFlowStatusCard({
        title: tr('header.wifi', 'Réseau'),
        icon: networkIsEthernet ? 'ethernet' : 'wifi',
        ok: wifiReady,
        iconLabel: wifiReady ? tr('info.state.connected', 'Connecté') : tr('info.state.disconnected', 'Déconnecté'),
        rows: networkRows
      });
      appendFlowStatusCard({
        title: 'MQTT',
        cardClass: 'status-card-mqtt',
        icon: 'mqtt',
        ok: mqttReady,
        iconLabel: mqttReady ? 'MQTT connecte' : 'MQTT deconnecte',
        rows: [
          ['Serveur', mqttServer]
        ],
        extras: [
          buildMqttStatsStrip([
            {
              label: 'Anomalies',
              title: 'Anomalies MQTT totalisees (ignores + contenu invalide + erreurs de traitement)',
              value: mqttIssueCount
            },
            {
              label: 'Ignores',
              title: 'Messages MQTT ignores ou rejetes (drops RX + payload trop volumineux)',
              value: (Number(mqttRxDrop) || 0) + (Number(mqttOversizeDrop) || 0)
            },
            {
              label: 'Contenu',
              title: 'Messages MQTT recus mais invalides ou impossibles a parser',
              value: mqttParseFail
            },
            {
              label: 'Traitement',
              title: 'Messages MQTT recus mais ayant echoue pendant le traitement applicatif',
              value: mqttHandlerFail
            }
          ])
        ]
      });
      appendFlowStatusCard({
        title: 'Mesures Bassin',
        cardClass: 'status-card-pool-metrics',
        icon: 'pool',
        ok: poolMetricsReady,
        iconLabel: poolMetricsReady ? 'Mesures bassin disponibles' : 'Mesures bassin indisponibles',
        rows: poolMetricRows
      });
      appendFlowStatusCard({
        title: 'Etats Bassin',
        icon: 'pump',
        ok: poolStatesReady,
        iconLabel: poolStatesReady ? 'Etats bassin disponibles' : 'Etats bassin indisponibles',
        rows: [],
        extras: poolStateGrid ? [poolStateGrid] : []
      });
      appendFlowStatusCard({
        title: 'flow.io',
        icon: 'system',
        ok: localReady,
        iconLabel: localReady ? 'flow.io disponible' : 'flow.io indisponible',
        rows: [
          ['Firmware', localFirmwareVersion],
          ['Uptime', createFlowLiveValue('uptime', localUptimeMs, Date.now())],
          ['Heap libre', fmtFlowBytes(localHeapFree)],
          ['Heap min', fmtFlowBytes(localHeapMin)]
        ]
      });
      appendFlowStatusCard({
        title: 'flow.io',
        icon: 'system',
        ok: systemReady,
        iconLabel: systemReady ? 'Systeme joignable' : 'Systeme indisponible',
        rows: [
          ['Firmware', firmware],
          ['Uptime', createFlowLiveValue('uptime', uptimeMs, Date.now())],
          ['Heap libre', fmtFlowBytes(heapFree)],
          ['Heap min', fmtFlowBytes(heapMin)]
        ]
      });

      flowStatusChip.textContent = i2cLinkOk
        ? 'flow.io disponible'
        : 'Connexion flow.io a verifier';
      flowStatusRaw.hidden = true;
      flowStatusRaw.classList.remove('is-skeleton');
      flowStatusRaw.innerHTML = '';
      refreshFlowStatusLiveValues();
      const pageStatus = document.getElementById('page-status');
      if (pageStatus && pageStatus.classList.contains('active')) {
        ensureFlowStatusLiveTimer();
      } else {
        stopFlowStatusLiveTimer();
      }
    }

    async function refreshFlowStatus(forceRefresh) {
      const reqSeq = ++flowStatusReqSeq;
      const cachedData = !forceRefresh ? getCachedFlowStatusData() : null;
      if (cachedData) {
        renderFlowStatus(cachedData);
      } else {
        renderFlowStatusSkeleton();
      }
      try {
        const domainData = {};
        for (const domainKey of flowStatusDomainKeys) {
          domainData[domainKey] = await fetchFlowStatusDomain(domainKey, !!forceRefresh, 'status');
          if (reqSeq !== flowStatusReqSeq) return;
        }
        const data = buildFlowStatusFromDomains(domainData);
        if (!data) throw new Error('statut indisponible');
        renderFlowStatus(data);
      } catch (err) {
        if (reqSeq !== flowStatusReqSeq) return;
        const fallbackData = getCachedFlowStatusData();
        if (fallbackData) {
          renderFlowStatus(fallbackData);
          flowStatusChip.textContent = 'statut affiche depuis le cache local';
          return;
        }
        flowStatusRaw.hidden = true;
        flowStatusRaw.classList.remove('is-skeleton');
        flowStatusChip.textContent = 'erreur lecture statut';
        flowStatusGrid.innerHTML = '';
        flowStatusRaw.innerHTML = '';
      }
    }

    function stopIoSummaryTimer() {
      ioSummaryPoller.stop();
    }

    function startIoSummaryTimer() {
      ioSummaryPoller.start();
    }

    function ioSummaryStateLabel(state, reason) {
      const key = String(state || '').trim().toLowerCase();
      if (key === 'active') return tr('io.state.active', 'Actif');
      if (key === 'sleeping') return tr('io.state.sleeping', 'Veille');
      if (key === 'manually_disabled') return tr('io.state.manuallyDisabled', 'Désactivé manuellement');
      if (key === 'hidden') return reason === 'program_paused'
        ? tr('io.state.paused', 'En pause') : tr('io.state.hidden', 'Masquée');
      if (key === 'error') return tr('io.state.error', 'Erreur');
      return key || '-';
    }

    function ioSummaryStateClass(state) {
      const key = String(state || '').trim().toLowerCase();
      if (key === 'active') return 'is-active';
      if (key === 'manually_disabled') return 'is-disabled';
      if (key === 'hidden') return 'is-hidden';
      if (key === 'error') return 'is-error';
      return 'is-sleeping';
    }

    function ioSummaryText(value, fallback) {
      const text = String(value === null || value === undefined ? '' : value).trim();
      return text || fallback || '-';
    }

    function ioSummaryNumber(value) {
      const n = Number(value);
      return Number.isFinite(n) ? n : 0;
    }

    function ioSummarySlotLabel(row) {
      const kind = ioSummaryText(row && row.io_slot, '');
      const idx = Number(row && row.io_slot_index);
      const prefixes = { analog_in: 'a', digital_in: 'i', digital_out: 'd' };
      if (!kind) return '-';
      if (Number.isInteger(idx) && idx >= 0 && Object.prototype.hasOwnProperty.call(prefixes, kind)) {
        return prefixes[kind] + String(idx).padStart(2, '0');
      }
      return Number.isFinite(idx) ? (kind + ' #' + idx) : kind;
    }

    function ioSummaryIoIdLabel(row) {
      const explicit = String(row && row.io_id_label !== null && row.io_id_label !== undefined ? row.io_id_label : '').trim();
      if (explicit) return explicit;
      const id = Number(row && row.io_id);
      if (!Number.isFinite(id) || id === 65535) return tr('io.unassigned', 'Non affecté');
      return String(id);
    }

    function createIoDirectionBadge(direction) {
      const key = String(direction || '').trim().toLowerCase();
      const badge = document.createElement('span');
      badge.className = 'io-direction-badge ' + (key === 'input' ? 'is-input' : key === 'output' ? 'is-output' : 'is-unknown');

      const label = key === 'input'
        ? tr('io.direction.input', 'Entrée')
        : key === 'output'
          ? tr('io.direction.output', 'Sortie')
          : tr('io.direction.unknown', 'Inconnu');
      badge.title = label;
      badge.setAttribute('aria-label', label);
      badge.tabIndex = 0;

      const icon = document.createElement('span');
      icon.className = 'io-direction-icon';
      icon.setAttribute('aria-hidden', 'true');
      icon.textContent = key === 'input' ? '⇥' : key === 'output' ? '↦' : '?';

      badge.appendChild(icon);
      return badge;
    }

    function createIoOptionalCell(value) {
      const content = document.createElement('span');
      if (value !== null && value !== undefined) content.textContent = String(value).trim();
      return content;
    }

    function appendIoSummaryCard(title, value, summary, state) {
      if (!ioSummaryCards) return;
      const index = ioSummaryCardRenderIndex++;
      const existing = ioSummaryCards.children[index];
      const nextStateClass = 'io-summary-card-value ' + ioSummaryStateClass(state);
      const nextValue = String(value);
      if (existing && !existing.classList.contains('status-card-skeleton')) {
        const heading = existing.querySelector('h3');
        const detail = existing.querySelector('.status-card-summary');
        const metric = existing.querySelector('.io-summary-card-value');
        if (heading && detail && metric) {
          if (heading.textContent !== title) heading.textContent = title;
          if (detail.textContent !== summary) detail.textContent = summary;
          if (metric.textContent !== nextValue) metric.textContent = nextValue;
          if (metric.className !== nextStateClass) metric.className = nextStateClass;
          return;
        }
      }

      const card = document.createElement('div');
      card.className = 'status-card io-summary-card';
      const head = document.createElement('div');
      head.className = 'status-card-head';
      const copy = document.createElement('div');
      const h3 = document.createElement('h3');
      h3.textContent = title;
      const p = document.createElement('p');
      p.className = 'status-card-summary';
      p.textContent = summary;
      copy.appendChild(h3);
      copy.appendChild(p);
      const metric = document.createElement('span');
      metric.className = nextStateClass;
      metric.textContent = nextValue;
      head.appendChild(copy);
      head.appendChild(metric);
      card.appendChild(head);
      if (existing) ioSummaryCards.replaceChild(card, existing);
      else ioSummaryCards.appendChild(card);
    }

    function appendIoSummarySkeletonCard(title, summary) {
      if (!ioSummaryCards) return;
      const card = document.createElement('div');
      card.className = 'status-card io-summary-card status-card-skeleton';

      const head = document.createElement('div');
      head.className = 'status-card-head';
      const copy = document.createElement('div');
      const h3 = document.createElement('h3');
      h3.textContent = title;
      const p = document.createElement('p');
      p.className = 'status-card-summary';
      p.textContent = summary;
      copy.appendChild(h3);
      copy.appendChild(p);

      const metric = document.createElement('span');
      metric.className = 'io-summary-card-value is-sleeping';
      metric.appendChild(createSkeletonLine('io-summary-card-value-skeleton', 100));
      head.appendChild(copy);
      head.appendChild(metric);
      card.appendChild(head);
      ioSummaryCards.appendChild(card);
    }

    function ioSummaryReasonLabel(reason) {
      switch (reason) {
        case 'waiting_for_circulation': return tr('io.reason.waitingForCirculation', 'En attente de circulation');
        case 'program_paused': return tr('io.reason.programPaused', 'Publication suspendue par le programme');
        default: return ioSummaryText(reason, '');
      }
    }

    function createIoStateBadge(state, reason) {
      const badge = document.createElement('span');
      badge.className = 'io-state-badge ' + ioSummaryStateClass(state);
      badge.textContent = ioSummaryStateLabel(state, reason);
      if (reason) {
        badge.title = ioSummaryReasonLabel(reason);
        if (state === 'hidden') badge.textContent += ' — ' + badge.title;
      }
      return badge;
    }

    function createIoDeviceStateBadge(row) {
      const badge = createIoStateBadge(row.state, row.reason);
      const device = row.pool_device;
      if (!device || !device.enabled || (device.block_code !== 0 && device.block_code !== 2)) return badge;
      switch (device.interlock_state) {
        case 1:
          badge.title = tr('io.interlock.unavailable', 'Démarrage indisponible : dépendance non satisfaite');
          break;
        case 2:
          badge.textContent = tr('io.interlock.rejected', 'Bloqué par interlock');
          badge.title = tr('io.interlock.unavailable', 'Démarrage indisponible : dépendance non satisfaite');
          return badge;
        case 3:
          badge.textContent = tr('io.interlock.stopped', 'Arrêt de sécurité : interlock');
          return badge;
      }
      if (row.state === 'active' && !device.actual_on) {
        badge.className = 'io-state-badge is-sleeping';
        badge.textContent = tr('io.state.stopped', 'Arrêté');
      }
      return badge;
    }

    function ioDeviceLastValueLabel(row) {
      const value = ioSummaryText(row && row.last_value, '-');
      const label = actuatorControlLabel(row && row.pool_device && row.pool_device.control);
      return label ? (value + ' [' + label + ']') : value;
    }

    // Re-render rows only when their input data changed, preserving all columns,
    // statuses, live readings and localized titles without rebuilding the table.
    function createIoCompactTable(title, columns, rows, cacheKey) {
      const rowList = Array.isArray(rows) ? rows : [];
      const headerSignature = JSON.stringify([
        title, webUiLocale, columns.map((col) => [col.key, col.label])
      ]);
      const cached = cacheKey ? ioSummaryTableViews.get(cacheKey) : null;
      if (cached && cached.headerSignature === headerSignature &&
          cached.rows.length === rowList.length) {
        rowList.forEach((row, rowIndex) => {
          const signature = JSON.stringify(row);
          if (cached.signatures[rowIndex] === signature) return;
          const cells = cached.rows[rowIndex];
          columns.forEach((column, columnIndex) => {
            const td = cells[columnIndex];
            const rendered = typeof column.render === 'function' ? column.render(row) : row[column.key];
            if (rendered instanceof Node) {
              td.replaceChildren(rendered);
            } else {
              const display = ioSummaryText(rendered, '-');
              if (td.textContent !== display) td.textContent = display;
            }
          });
          cached.signatures[rowIndex] = signature;
        });
        return cached.section;
      }

      const section = document.createElement('section');
      section.className = 'io-table-section';
      const heading = document.createElement('div');
      heading.className = 'control-section-title ui-heading-inline';
      const icon = document.createElement('span');
      icon.className = 'ui-msr ui-msr-sm';
      icon.setAttribute('aria-hidden', 'true');
      icon.textContent = 'table_chart';
      const text = document.createElement('span');
      text.textContent = title;
      heading.appendChild(icon);
      heading.appendChild(text);
      section.appendChild(heading);

      const shell = document.createElement('div');
      shell.className = 'io-table-shell';
      const table = document.createElement('table');
      table.className = 'io-compact-table';
      const thead = document.createElement('thead');
      const headRow = document.createElement('tr');
      columns.forEach((column) => {
        const th = document.createElement('th');
        th.scope = 'col';
        th.textContent = column.label;
        headRow.appendChild(th);
      });
      thead.appendChild(headRow);
      table.appendChild(thead);

      const tbody = document.createElement('tbody');
      const rowCells = [];
      const signatures = [];
      rowList.forEach((row) => {
        const trEl = document.createElement('tr');
        const cells = [];
        columns.forEach((column) => {
          const td = document.createElement('td');
          const rendered = typeof column.render === 'function' ? column.render(row) : row[column.key];
          if (rendered instanceof Node) {
            td.appendChild(rendered);
          } else {
            td.textContent = ioSummaryText(rendered, '-');
          }
          trEl.appendChild(td);
          cells.push(td);
        });
        tbody.appendChild(trEl);
        rowCells.push(cells);
        signatures.push(JSON.stringify(row));
      });
      if (!rowList.length) {
        const trEl = document.createElement('tr');
        const td = document.createElement('td');
        td.colSpan = columns.length;
        td.className = 'io-empty-cell';
        td.textContent = tr('io.empty', 'Aucune donnée.');
        trEl.appendChild(td);
        tbody.appendChild(trEl);
      }
      table.appendChild(tbody);
      shell.appendChild(table);
      section.appendChild(shell);
      if (cacheKey) ioSummaryTableViews.set(cacheKey, {
        section, headerSignature, rows: rowCells, signatures
      });
      return section;
    }

    function createIoSummaryTableSkeleton(title, labels, rowCount) {
      const widths = [72, 54, 48, 42, 64, 58, 46];
      const columns = (labels || []).map((label, index) => ({
        key: 'c' + index,
        label,
        render: () => createSkeletonLine('io-table-skeleton-line', widths[index % widths.length])
      }));
      const rows = Array.from({ length: Math.max(1, rowCount || 1) }, () => ({}));
      return createIoCompactTable(title, columns, rows);
    }

    function renderIoSummarySkeleton() {
      ioSummaryTableViews.clear();
      if (ioSummaryCards) {
        ioSummaryCards.innerHTML = '';
        appendIoSummarySkeletonCard(
          tr('io.cards.bindingPorts', 'BindingPorts'),
          tr('io.cards.bindingPorts.summary', 'ports physiques actifs')
        );
        appendIoSummarySkeletonCard(
          tr('io.cards.ioslots', 'IOSlots'),
          tr('io.cards.ioslots.summary', 'slots logiques actifs')
        );
        appendIoSummarySkeletonCard(
          tr('io.cards.domainSlots', 'DomainSlots'),
          tr('io.cards.domainSlots.summary', 'slots domaine actifs')
        );
        appendIoSummarySkeletonCard(
          tr('io.cards.manuallyDisabled', 'Désactivés manuellement'),
          tr('io.status.loading', 'Chargement...')
        );
        appendIoSummarySkeletonCard(
          tr('io.cards.errors', 'Slots en erreur'),
          tr('io.status.loading', 'Chargement...')
        );
      }
      if (ioSummaryTables) {
        ioSummaryTables.innerHTML = '';
        ioSummaryTables.appendChild(createIoSummaryTableSkeleton(
          tr('io.table.drivers', 'Affectations par driver'),
          [
            tr('io.col.driver', 'Driver'),
            tr('io.col.active', 'Actifs'),
            tr('io.col.manuallyDisabled', 'Désactivés'),
            tr('io.col.errors', 'Erreurs')
          ],
          3
        ));
        ioSummaryTables.appendChild(createIoSummaryTableSkeleton(
          tr('io.table.bindingPorts', 'BindingPorts'),
          [
            tr('io.col.port', 'Port'),
            tr('io.col.boardPort', 'Port carte'),
            tr('io.col.direction', 'Sens'),
            tr('io.col.driver', 'Driver'),
            tr('io.col.channel', 'Canal interne'),
            tr('io.col.state', 'Etat'),
            tr('io.col.lastValue', 'Dernière valeur'),
            tr('io.col.ioId', 'IoId')
          ],
          4
        ));
        ioSummaryTables.appendChild(createIoSummaryTableSkeleton(
          tr('io.table.ioSlots', 'IOSlots'),
          [
            tr('io.col.slot', 'Slot'),
            tr('io.col.configName', 'Nom config'),
            tr('io.col.resolvedPort', 'Port'),
            tr('io.col.driver', 'Driver'),
            tr('io.col.channel', 'Canal interne'),
            tr('io.col.state', 'Etat'),
            tr('io.col.lastValue', 'Dernière valeur'),
            tr('io.col.error', 'Erreur')
          ],
          4
        ));
        ioSummaryTables.appendChild(createIoSummaryTableSkeleton(
          tr('io.table.domainSlots', 'DomainSlots'),
          [
            tr('io.col.domainSlot', 'Domaine'),
            tr('io.col.ioName', 'IONAME'),
            tr('io.col.ioSlot', 'IOSlot'),
            tr('io.col.state', 'Etat'),
            tr('io.col.lastValue', 'Dernière valeur')
          ],
          4
        ));
      }
    }

    function renderIoSummary(data) {
      const summary = data && typeof data.summary === 'object' ? data.summary : {};
      const drivers = Array.isArray(data && data.drivers) ? data.drivers : [];
      const bindingPorts = Array.isArray(data && data.binding_ports) ? data.binding_ports : [];
      const ioSlots = Array.isArray(data && data.io_slots) ? data.io_slots : [];
      const domainSlots = Array.isArray(data && data.domain_slots) ? data.domain_slots : [];
      const errors = Array.isArray(data && data.error_slots) ? data.error_slots : [];

      if (ioSummaryCards) {
        ioSummaryCardRenderIndex = 0;
        appendIoSummaryCard(
          tr('io.cards.bindingPorts', 'BindingPorts'),
          ioSummaryNumber(summary.binding_ports_active) + '/' + ioSummaryNumber(summary.binding_ports_total),
          tr('io.cards.bindingPorts.summary', 'ports physiques actifs'),
          ioSummaryNumber(summary.binding_ports_error) ? 'error' : 'active'
        );
        appendIoSummaryCard(
          tr('io.cards.ioslots', 'IOSlots'),
          ioSummaryNumber(summary.io_slots_active) + '/' + ioSummaryNumber(summary.io_slots_total),
          tr('io.cards.ioslots.summary', 'slots logiques actifs'),
          ioSummaryNumber(summary.io_slots_error) ? 'error' : 'active'
        );
        appendIoSummaryCard(
          tr('io.cards.domainSlots', 'DomainSlots'),
          ioSummaryNumber(summary.domain_slots_active) + '/' + ioSummaryNumber(summary.domain_slots_total),
          tr('io.cards.domainSlots.summary', 'slots domaine actifs'),
          ioSummaryNumber(summary.domain_slots_error) ? 'error' : 'active'
        );
        appendIoSummaryCard(
          tr('io.cards.manuallyDisabled', 'Désactivés manuellement'),
          ioSummaryNumber(summary.io_slots_manually_disabled),
          tr('io.cards.manuallyDisabled.summary', 'slots désactivés par configuration'),
          ioSummaryNumber(summary.io_slots_manually_disabled) ? 'manually_disabled' : 'active'
        );
        appendIoSummaryCard(
          tr('io.cards.hidden', 'Mesures masquées'),
          ioSummaryNumber(summary.io_slots_hidden),
          tr('io.cards.hidden.summary', 'publication suspendue par le programme'),
          'hidden'
        );
        appendIoSummaryCard(
          tr('io.cards.errors', 'Slots en erreur'),
          ioSummaryNumber(summary.error_slots),
          errors.length ? errors.map((slot) => ioSummaryText(slot.label, slot.io_slot)).slice(0, 3).join(', ') : tr('io.cards.errors.none', 'aucune erreur active'),
          errors.length ? 'error' : 'active'
        );
        while (ioSummaryCards.children.length > ioSummaryCardRenderIndex) {
          ioSummaryCards.lastElementChild.remove();
        }
      }

      if (ioSummaryTables) {
        const sections = [];
        sections.push(createIoCompactTable(
          tr('io.table.drivers', 'Affectations par driver'),
          [
            { key: 'driver', label: tr('io.col.driver', 'Driver') },
            { key: 'active_slots', label: tr('io.col.active', 'Actifs') },
            { key: 'manually_disabled_slots', label: tr('io.col.manuallyDisabled', 'Désactivés') },
            { key: 'hidden_slots', label: tr('io.col.hidden', 'Masquées') },
            { key: 'error_slots', label: tr('io.col.errors', 'Erreurs') }
          ],
          drivers,
          'drivers'
        ));
        sections.push(createIoCompactTable(
          tr('io.table.bindingPorts', 'BindingPorts'),
          [
            { key: 'port_id', label: tr('io.col.port', 'Port') },
            { key: 'board_port', label: tr('io.col.boardPort', 'Port carte'), render: (row) => ioSummaryText(row.board_port, '-') },
            { key: 'direction', label: tr('io.col.direction', 'Sens'), render: (row) => createIoDirectionBadge(row.direction) },
            { key: 'driver', label: tr('io.col.driver', 'Driver') },
            { key: 'channel', label: tr('io.col.channel', 'Canal interne') },
            { key: 'state', label: tr('io.col.state', 'Etat'), render: (row) => createIoStateBadge(row.state, row.reason) },
            { key: 'last_value', label: tr('io.col.lastValue', 'Dernière valeur') },
            { key: 'io_id', label: tr('io.col.ioId', 'IoId'), render: (row) => ioSummaryIoIdLabel(row) }
          ],
          bindingPorts,
          'binding-ports'
        ));
        sections.push(createIoCompactTable(
          tr('io.table.ioSlots', 'IOSlots'),
          [
            { key: 'io_slot', label: tr('io.col.slot', 'Slot'), render: (row) => ioSummarySlotLabel(row) },
            { key: 'config_name', label: tr('io.col.configName', 'Nom config'), render: (row) => ioSummaryText(row.config_name, '-') },
            { key: 'resolved_binding_port', label: tr('io.col.resolvedPort', 'Port') },
            { key: 'driver', label: tr('io.col.driver', 'Driver'), render: (row) => createIoOptionalCell(row.driver) },
            { key: 'channel', label: tr('io.col.channel', 'Canal interne'), render: (row) => createIoOptionalCell(row.channel) },
            { key: 'state', label: tr('io.col.state', 'Etat'), render: (row) => createIoDeviceStateBadge(row) },
            { key: 'last_value', label: tr('io.col.lastValue', 'Dernière valeur'), render: (row) => ioDeviceLastValueLabel(row) },
            { key: 'error', label: tr('io.col.error', 'Erreur') }
          ],
          ioSlots,
          'io-slots'
        ));
        sections.push(createIoCompactTable(
          tr('io.table.domainSlots', 'DomainSlots'),
          [
            { key: 'display_name', label: tr('io.col.domainSlot', 'Domaine') },
            { key: 'io_name', label: tr('io.col.ioName', 'IONAME'), render: (row) => ioSummaryText(row.io_name, '-') },
            { key: 'io_slot', label: tr('io.col.ioSlot', 'IOSlot'), render: (row) => ioSummarySlotLabel(row) },
            { key: 'state', label: tr('io.col.state', 'Etat'), render: (row) => createIoDeviceStateBadge(row) },
            { key: 'last_value', label: tr('io.col.lastValue', 'Dernière valeur'), render: (row) => ioDeviceLastValueLabel(row) }
          ],
          domainSlots,
          'domain-slots'
        ));
        sections.forEach((section, index) => {
          if (ioSummaryTables.children[index] !== section) {
            ioSummaryTables.insertBefore(section, ioSummaryTables.children[index] || null);
          }
        });
        while (ioSummaryTables.children.length > sections.length) {
          ioSummaryTables.lastElementChild.remove();
        }
      }
    }

    // Keep IOSlots and DomainSlots aligned with the Config Store ranges:
    // analog a00..a23, input i00..i15, then outputs d00..d23.
    function ioCablageSlotCompare(a, b) {
      const rank = { analog_in: 0, digital_in: 1, digital_out: 2 };
      const ak = Object.prototype.hasOwnProperty.call(rank, a && a.io_slot) ? rank[a.io_slot] : 3;
      const bk = Object.prototype.hasOwnProperty.call(rank, b && b.io_slot) ? rank[b.io_slot] : 3;
      if (ak !== bk) return ak - bk;
      const ai = Number(a && a.io_slot_index);
      const bi = Number(b && b.io_slot_index);
      if (Number.isFinite(ai) && Number.isFinite(bi) && ai !== bi) return ai - bi;
      return Number(a && a.io_id) - Number(b && b.io_id);
    }

    function mergeIoTopologyAndRuntime(topology, runtime) {
      const bindingRuntime = new Map(
        (Array.isArray(runtime && runtime.binding_ports) ? runtime.binding_ports : [])
          .map((row) => [Number(row && row.port_id), row])
      );
      // Generic IOSlots are keyed by stable IoId. Several slots have no
      // Pool DomainSlot, so domain_slot_id cannot be used as a merge key.
      const ioRuntime = new Map(
        (Array.isArray(runtime && runtime.io_slots) ? runtime.io_slots : [])
          .map((row) => [Number(row && row.io_id), row])
      );
      const domainRuntime = new Map(
        (Array.isArray(runtime && runtime.domain_slots) ? runtime.domain_slots : [])
          .map((row) => [Number(row && row.domain_slot_id), row])
      );

      return {
        ok: true,
        summary: runtime && runtime.summary,
        drivers: Array.isArray(runtime && runtime.drivers) ? runtime.drivers : [],
        binding_ports: (Array.isArray(topology && topology.binding_ports) ? topology.binding_ports : [])
          .map((row) => Object.assign({}, row, bindingRuntime.get(Number(row && row.port_id)) || {})),
        io_slots: (Array.isArray(topology && topology.io_slots) ? topology.io_slots : [])
          .map((row) => Object.assign({}, row, ioRuntime.get(Number(row && row.io_id)) || {}))
          .sort(ioCablageSlotCompare),
        domain_slots: (Array.isArray(topology && topology.domain_slots) ? topology.domain_slots : [])
          .map((row) => Object.assign({}, row, domainRuntime.get(Number(row && row.domain_slot_id)) || {}))
          .sort(ioCablageSlotCompare),
        error_slots: Array.isArray(runtime && runtime.error_slots) ? runtime.error_slots : []
      };
    }

    async function fetchIoTopology(forceRefresh) {
      if (!forceRefresh && ioTopologyCache) return ioTopologyCache;
      if (ioTopologyLoadPromise) return ioTopologyLoadPromise;
      ioTopologyLoadPromise = fetchOkJson(
        '/api/io/topology',
        { cache: 'no-store' },
        'topologie entrées/sorties indisponible'
      ).then((data) => {
        ioTopologyCache = data;
        return data;
      }).finally(() => {
        ioTopologyLoadPromise = null;
      });
      return ioTopologyLoadPromise;
    }

    async function fetchIoRuntime() {
      return fetchOkJson(
        '/api/io/runtime',
        { cache: 'no-store' },
        'état entrées/sorties indisponible'
      );
    }

    async function fetchIoSummary(forceTopologyRefresh) {
      let results = await Promise.all([
        fetchIoTopology(!!forceTopologyRefresh),
        fetchIoRuntime()
      ]);
      let topology = results[0];
      let runtime = results[1];
      const topologyRevision = Number(topology && topology.revision);
      const runtimeRevision = Number(runtime && runtime.topology_revision);
      if (Number.isFinite(runtimeRevision) && runtimeRevision !== topologyRevision) {
        results = await Promise.all([fetchIoTopology(true), fetchIoRuntime()]);
        topology = results[0];
        runtime = results[1];
      }
      return mergeIoTopologyAndRuntime(topology, runtime);
    }

    function refreshIoSummary(forceRefresh) {
      // Navigation and the 10-second timer can overlap: share a single read.
      if (ioSummaryRefreshPromise) return ioSummaryRefreshPromise;
      const reqSeq = ++ioSummaryReqSeq;
      if (forceRefresh || !ioSummaryLoadedOnce) renderIoSummarySkeleton();
      ioSummaryRefreshPromise = (async () => {
        try {
          const data = await fetchIoSummary(forceRefresh || !ioTopologyCache);
          if (reqSeq !== ioSummaryReqSeq) return;
          ioSummaryLoadedOnce = true;
          renderIoSummary(data);
        } catch (err) {
          if (reqSeq !== ioSummaryReqSeq) return;
          // Keep the last complete snapshot instead of clearing all tables
          // when one transient HTTP request fails.
          if (!ioSummaryLoadedOnce && ioSummaryTables) ioSummaryTables.innerHTML = '';
        }
      })().finally(() => {
        ioSummaryRefreshPromise = null;
      });
      return ioSummaryRefreshPromise;
    }

    async function onIoSummaryPageShown() {
      startIoSummaryTimer();
      await refreshIoSummary(!ioSummaryLoadedOnce && !ioTopologyCache);
    }

    function createDashboardLiveUpdates(options) {
      const allDomains = 15;
      let source = null;
      let connected = false;
      let revision = null;
      let lastMessageAt = 0;
      let lastFullRefreshAt = 0;
      let pending = 0;
      let running = false;
      let timer = null;
      let reconnectTimer = null;
      let session = 0;

      function schedule(delay = 80) {
        if (timer !== null || running || !pending || !options.isActive()) return;
        timer = setTimeout(flush, delay);
      }

      function mark(domains) {
        if (!domains || !options.isActive()) return;
        // Invalidate immediately, including when an HTTP read is still in flight.
        options.invalidate();
        pending |= domains;
        schedule();
      }

      async function flush() {
        timer = null;
        if (running || !pending || !options.isActive()) return;
        const domains = pending;
        const requestSession = session;
        pending = 0;
        running = true;
        let retryDelay = 80;
        try {
          await options.refresh(domains);
          if (requestSession === session && domains === allDomains) lastFullRefreshAt = Date.now();
        } catch (err) {
          if (requestSession === session) pending |= domains;
          retryDelay = 2000;
        } finally {
          running = false;
          schedule(retryDelay);
        }
      }

      function disconnect() {
        const previous = source;
        source = null;
        connected = false;
        if (previous) previous.close();
      }

      function start() {
        if (!options.isActive() || !options.canStream() || source) return;
        revision = null;
        const current = options.openSource();
        source = current;
        current.onopen = () => {
          if (source !== current) return;
          connected = true;
          lastMessageAt = Date.now();
          mark(allDomains);
        };
        current.addEventListener('runtime', (event) => {
          if (source !== current) return;
          let data;
          try { data = JSON.parse(event.data); } catch (err) { return; }
          if (!data || !Number.isInteger(data.revision) || data.revision < 1 || data.revision > 4294967295 ||
              !Number.isInteger(data.domains) || data.domains < 0 || data.domains > allDomains) return;
          connected = true;
          lastMessageAt = Date.now();
          const expected = revision === 4294967295 ? 1 : revision + 1;
          const missed = revision !== null && data.revision !== revision &&
            (data.domains === 0 || data.revision !== expected);
          revision = data.revision;
          mark(missed ? allDomains : data.domains);
        });
        current.onerror = () => {
          if (source !== current) return;
          const wasConnected = connected;
          connected = false;
          if (wasConnected) mark(allDomains);
          // Native EventSource retries transport losses. HTTP rejection can
          // leave it CLOSED, so retry that case explicitly while the page is visible.
          if (current.readyState === 2 && reconnectTimer === null) {
            reconnectTimer = setTimeout(() => {
              reconnectTimer = null;
              if (source !== current) return;
              disconnect();
              start();
            }, 3000);
          }
        };
      }

      function isConnected() {
        return connected && Date.now() - lastMessageAt < 35000;
      }

      function poll() {
        if (!options.isActive()) return;
        if (connected && !isConnected()) disconnect();
        start();
        if (!isConnected() || Date.now() - lastFullRefreshAt >= 60000) mark(allDomains);
        else mark(8); // Sensor readings continue to refresh every ten seconds.
      }

      function stop() {
        ++session;
        disconnect();
        if (timer !== null) clearTimeout(timer);
        if (reconnectTimer !== null) clearTimeout(reconnectTimer);
        timer = null;
        reconnectTimer = null;
        pending = 0;
      }

      return { start, stop, poll, isConnected };
    }

    async function refreshDashboardLiveDomains(domains) {
      const bindings = [['mode', 1], ['equipements', 2], ['alarm', 4], ['sondes', 8]];
      const selected = bindings.filter(([, mask]) => (domains & mask) !== 0).map(([domain]) => domain);
      const tasks = selected.map((domain) => loadPoolMeasureDomain(domain, false));
      tasks.push(refreshRuntimeActionDialog(selected));
      if (domains & 7) tasks.push(refreshPoolOverview(false));
      await Promise.all(tasks);
      const failed = selected.find((domain) => poolMeasureDomainState[domain].error);
      if (failed) throw new Error(poolMeasureDomainState[failed].error);
    }

    function stopPoolMeasuresTimer() {
      poolMeasuresPoller.stop();
      dashboardLiveUpdates.stop();
    }

    function startPoolMeasuresTimer() {
      poolMeasuresPoller.start();
      dashboardLiveUpdates.start();
    }

    function normalizeRuntimeMeasureDomainKey(domain) {
      const key = String(domain || '').trim().toLowerCase();
      return runtimeMeasureDomainKeys.includes(key) ? key : '';
    }

    function runtimeManifestDomainKeys() {
      const keys = runtimeMeasureDomainKeys.slice();
      infoFlowDomainKeys.forEach((domainKey) => {
        if (!keys.includes(domainKey)) keys.push(domainKey);
      });
      return keys;
    }

    function normalizeRuntimeManifestDomainKey(domain) {
      const key = String(domain || '').trim().toLowerCase();
      return runtimeManifestDomainKeys().includes(key) ? key : '';
    }

    function createEmptyRuntimeManifestDomainCache() {
      const cache = {};
      runtimeManifestDomainKeys().forEach((domainKey) => {
        cache[domainKey] = [];
      });
      return cache;
    }

    function dashboardMeasureDomainKeys() {
      return runtimeMeasureDomainKeys.slice();
    }

    function registerRuntimeManifestEntry(cache, entry) {
      if (!entry || entry.selectableOnly === true || !Number.isFinite(Number(entry.id))) return;
      const domainKey = normalizeRuntimeManifestDomainKey(entry.domain);
      if (!domainKey || !Array.isArray(cache[domainKey])) return;
      cache[domainKey].push(entry);
    }

    async function parseRuntimeManifestStreamIntoCache(response, cache) {
      const data = await response.json().catch(() => null);
      if (!data || typeof data !== 'object') {
        throw new Error('manifeste runtime invalide');
      }
      const values = Array.isArray(data.values) ? data.values : [];
      values.forEach((entry) => registerRuntimeManifestEntry(cache, entry));
    }

    async function loadRuntimeManifestDomains(forceRefresh) {
      if (!forceRefresh && runtimeManifestDomainCache) {
        return runtimeManifestDomainCache;
      }
      if (runtimeManifestDomainLoadPromise) {
        return runtimeManifestDomainLoadPromise;
      }

      runtimeManifestDomainLoadPromise = (async () => {
        const response = await fetchWithBusyRetry(assetUrl('/api/runtime/manifest'), {
          cache: forceRefresh ? 'no-store' : 'default'
        });
        if (!response.ok) throw new Error('manifeste runtime indisponible');
        const nextCache = createEmptyRuntimeManifestDomainCache();
        await parseRuntimeManifestStreamIntoCache(response, nextCache);
        runtimeManifestDomainCache = nextCache;
        return runtimeManifestDomainCache;
      })();

      try {
        return await runtimeManifestDomainLoadPromise;
      } finally {
        runtimeManifestDomainLoadPromise = null;
      }
    }

    async function runtimeMeasureEntriesForDomain(domainKey, forceRefresh) {
      const cleanDomain = normalizeRuntimeManifestDomainKey(domainKey);
      if (!cleanDomain) return [];
      const cache = await loadRuntimeManifestDomains(!!forceRefresh);
      return Array.isArray(cache[cleanDomain]) ? cache[cleanDomain] : [];
    }

    function formatRuntimeDomainLabel(domain) {
      const key = String(domain || '').trim().toLowerCase();
      if (key === 'mode') return 'Mode';
      if (key === 'equipements') return tr('dashboard.domain.equipements', 'Équipements');
      if (key === 'sondes') return 'Sondes';
      if (key === 'mqtt') return 'MQTT';
      if (key === 'wifi') return tr('header.wifi', 'Réseau');
      if (key === 'i2c') return 'I2C';
      if (key === 'system') return 'Système';
      if (key === 'alarm') return 'Alarmes';
      if (!key) return 'Runtime';
      return key.charAt(0).toUpperCase() + key.slice(1);
    }

    function formatRuntimeDomainTabLabel(domain) {
      const key = String(domain || '').trim().toLowerCase();
      if (key === 'equipements') return tr('dashboard.domain.equipements.short', 'Équip.');
      return formatRuntimeDomainLabel(key);
    }

    function runtimeMeasureDomainIcon(domain) {
      const icons = {
        mode: 'tune',
        equipements: 'settings',
        sondes: 'sensors',
        alarm: 'notifications_active'
      };
      const key = normalizeRuntimeMeasureDomainKey(domain);
      return icons[key] || 'monitoring';
    }

    function buildDashboardMeasureCardHeader(domainKey, titleText) {
      const head = document.createElement('div');
      head.className = 'pool-card-head dashboard-measure-card-head';

      const icon = document.createElement('span');
      icon.className = 'ui-msr pool-card-icon';
      icon.setAttribute('aria-hidden', 'true');
      icon.textContent = runtimeMeasureDomainIcon(domainKey);

      const titleWrap = document.createElement('div');
      titleWrap.className = 'pool-card-title-wrap';
      const title = document.createElement('h3');
      title.textContent = String(titleText || formatRuntimeDomainLabel(domainKey));
      titleWrap.appendChild(title);

      head.appendChild(icon);
      head.appendChild(titleWrap);
      return head;
    }

    function formatRuntimeGroupCardTitle(domain, group) {
      const domainLabel = formatRuntimeDomainLabel(domain);
      const groupLabel = String(group || '').trim();
      if (!groupLabel) return domainLabel;
      const comparableTitle = (value) => {
        const normalized = String(value || '').trim().toLowerCase();
        const ascii = typeof normalized.normalize === 'function'
          ? normalized.normalize('NFD').replace(/[\u0300-\u036f]/g, '')
          : normalized;
        return ascii.replace(/[^a-z0-9]+/g, '').replace(/s$/, '');
      };
      if (comparableTitle(groupLabel) === comparableTitle(domainLabel)) return domainLabel;
      return domainLabel + ' · ' + groupLabel;
    }

    function runtimeMeasureCssSlug(value) {
      const source = String(value || '').trim().toLowerCase();
      if (!source) return 'default';
      const normalized = typeof source.normalize === 'function'
        ? source.normalize('NFD').replace(/[\u0300-\u036f]/g, '')
        : source;
      const slug = normalized.replace(/[^a-z0-9]+/g, '-').replace(/^-+|-+$/g, '');
      return slug || 'default';
    }

    function formatStateDurationMs(ms) {
      const totalMs = Number(ms);
      if (!Number.isFinite(totalMs) || totalMs < 0) return '';
      const totalMinutes = Math.floor(totalMs / 60000);
      if (totalMinutes < 1) return Math.max(0, Math.round(totalMs / 1000)) + 's';
      const days = Math.floor(totalMinutes / 1440);
      const hours = Math.floor((totalMinutes % 1440) / 60);
      const minutes = totalMinutes % 60;
      if (days > 0) return days + 'j ' + String(hours).padStart(2, '0') + 'h';
      if (hours > 0) return hours + 'h ' + String(minutes).padStart(2, '0') + 'mn';
      return minutes + 'mn';
    }

    function formatStateSinceText(sinceMs) {
      const value = Number(sinceMs);
      if (!Number.isFinite(value) || value < 0) return '';
      const duration = formatStateDurationMs(value);
      if (!duration) return '';
      return tr('dashboard.state.since', 'depuis') + ' ' + duration;
    }

    function formatRuntimeDurationMs(ms) {
      const totalMs = Number(ms);
      if (!Number.isFinite(totalMs) || totalMs < 0) return '-';
      if (totalMs < 1000) return Math.round(totalMs) + ' ms';

      const totalSec = Math.floor(totalMs / 1000);
      const days = Math.floor(totalSec / 86400);
      const hours = Math.floor((totalSec % 86400) / 3600);
      const minutes = Math.floor((totalSec % 3600) / 60);
      const seconds = totalSec % 60;
      const parts = [];

      if (days > 0) parts.push(days + ' j');
      if (hours > 0) parts.push(hours + ' h');
      if (minutes > 0) parts.push(minutes + ' min');
      if (seconds > 0 || parts.length === 0) parts.push(seconds + ' s');

      return parts.slice(0, 2).join(' ');
    }

    async function fetchRuntimeValues(ids) {
      const cleanIds = (ids || [])
        .map((id) => Number(id))
        .filter((id) => Number.isFinite(id) && id > 0);
      if (!cleanIds.length) return [];
      const query = cleanIds.join(',');
      const data = await fetchOkJson(
        '/api/runtime/values?ids=' + encodeURIComponent(query),
        { cache: 'no-store' },
        'lecture runtime indisponible',
        fetchFlowRemoteQueued
      );
      if (!Array.isArray(data.values)) throw new Error('lecture runtime indisponible');
      return data.values;
    }

    function invalidatePoolDashboardSlots() {
      ++poolDashboardSlotsGeneration;
      poolDashboardSlotsCache = null;
      poolDashboardSlotsFetchedAt = 0;
    }

    async function fetchPoolDashboardSlots() {
      const cacheAgeMs = Date.now() - poolDashboardSlotsFetchedAt;
      if (poolDashboardSlotsCache && cacheAgeMs >= 0 && cacheAgeMs < 5000) {
        return poolDashboardSlotsCache;
      }
      if (poolDashboardSlotsLoadPromise) return poolDashboardSlotsLoadPromise;

      poolDashboardSlotsLoadPromise = (async () => {
        // An invalidation during the read must not repopulate the cache with
        // the old snapshot. All callers share the subsequent fresh read.
        for (;;) {
          const generation = poolDashboardSlotsGeneration;
          const data = await fetchOkJson(
            '/api/runtime/dashboard_slots',
            { cache: 'no-store' },
            'lecture slots tableau de bord indisponible'
          );
          if (generation !== poolDashboardSlotsGeneration) continue;
          poolDashboardSlotsCache = data && typeof data === 'object' ? data : {};
          poolDashboardSlotsFetchedAt = Date.now();
          return poolDashboardSlotsCache;
        }
      })();

      try {
        return await poolDashboardSlotsLoadPromise;
      } finally {
        poolDashboardSlotsLoadPromise = null;
      }
    }

    async function fetchPoolSondeSlots() {
      const data = await fetchPoolDashboardSlots();
      const slots = Array.isArray(data && data.slots) ? data.slots : [];
      return slots
        .filter((slot) => slot && slot.enabled === true)
        .map((slot) => {
          const idx = Number(slot && slot.slot);
          return {
            slot: Number.isFinite(idx) ? idx : 999,
            runtimeUiId: Number.isFinite(Number(slot && slot.runtime_ui_id)) ? Number(slot.runtime_ui_id) : 0,
            label: String(slot && slot.label ? slot.label : '').trim(),
            value: String(slot && slot.value ? slot.value : '').trim(),
            unit: String(slot && slot.unit ? slot.unit : '').trim(),
            bgColor: String(slot && slot.bg_color ? slot.bg_color : '').trim(),
            displayMode: String(slot && slot.display_mode ? slot.display_mode : 'a'),
            rangeMin: slot && slot.range_min !== undefined ? Number(slot.range_min) : null,
            rangeMax: slot && slot.range_max !== undefined ? Number(slot.range_max) : null,
            enabled: slot && slot.enabled !== false,
            available: !!(slot && slot.available)
          };
        })
        .filter((slot) => Number.isInteger(slot.slot) && slot.slot >= 0 && slot.slot < 64)
        .sort((a, b) => a.slot - b.slot);
    }

    // Dashboard sonde displays; the firmware accepts the same letters
    // (kWebSondeDisplayModes). The menu and the reading of saved settings both
    // use this list so a new display cannot be dropped back to automatic.
    const webSondeDisplayModes = [
      ['a', 'Automatique (jauge si plage disponible)'],
      ['r', 'Barre horizontale'],
      ['c', 'Cadran semi-circulaire'],
      ['f', 'Hélice (rotation)'],
      ['l', 'Voyant (deux états)'],
      ['v', 'Valeur seule']
    ];

    // Only the Web dashboard uses hmi/web/sondes. The TFT keeps its own slots.
    async function openWebSondeManagementDialog(trigger) {
      const dialog = document.createElement('dialog');
      dialog.className = 'runtime-action-dialog web-sonde-management-dialog';
      dialog.setAttribute('aria-labelledby', 'webSondeManagementTitle');
      const heading = document.createElement('h2');
      heading.id = 'webSondeManagementTitle';
      heading.textContent = tr('dashboard.sondes.manageTitle', 'Gérer les sondes du tableau de bord');
      const description = document.createElement('p');
      description.textContent = tr('dashboard.sondes.manageDescription',
        'Choisissez les mesures et leur ordre, leur nom, leur affichage et leur couleur. Le TFT reste indépendant.');
      const count = document.createElement('p');
      count.className = 'web-sonde-management-count';
      count.textContent = tr('dashboard.sondes.loading', 'Chargement des sondes…');

      const addRow = document.createElement('div');
      addRow.className = 'web-sonde-management-add';
      const available = document.createElement('select');
      available.className = 'control-input';
      available.setAttribute('aria-label', tr('dashboard.sondes.available', 'Sonde à ajouter'));
      const add = document.createElement('button');
      add.type = 'button';
      add.className = 'secondary';
      add.textContent = tr('dashboard.sondes.add', 'Ajouter');
      add.disabled = true;
      addRow.append(available, add);

      const list = document.createElement('div');
      list.className = 'web-sonde-management-grid';
      const feedback = document.createElement('p');
      feedback.className = 'runtime-action-dialog-feedback';
      feedback.setAttribute('role', 'status');
      const actions = document.createElement('div');
      actions.className = 'web-sonde-management-actions';
      const selectAll = document.createElement('button');
      selectAll.type = 'button';
      selectAll.className = 'secondary';
      selectAll.textContent = tr('dashboard.sondes.selectAll', 'Tout sélectionner');
      selectAll.disabled = true;
      const selectNone = document.createElement('button');
      selectNone.type = 'button';
      selectNone.className = 'secondary';
      selectNone.textContent = tr('dashboard.sondes.selectNone', 'Tout désélectionner');
      selectNone.disabled = true;
      const close = document.createElement('button');
      close.type = 'button';
      close.className = 'secondary web-sonde-management-close';
      close.appendChild(buildRuntimeActionIcon('close'));
      close.setAttribute('aria-label', tr('action.close', 'Fermer'));
      close.title = tr('action.close', 'Fermer');
      const save = document.createElement('button');
      save.type = 'button';
      save.className = 'btn-primary';
      save.textContent = tr('action.save', 'Enregistrer');
      save.disabled = true;

      // Same layout as the equipment management dialog: actions in the header,
      // with the icon-only close control at the far right (no footer buttons).
      const header = document.createElement('div');
      header.className = 'runtime-management-header web-sonde-management-header';
      const headerHeading = document.createElement('div');
      headerHeading.className = 'runtime-management-heading web-sonde-management-heading';
      headerHeading.append(heading, count);
      actions.append(selectAll, selectNone, save, close);
      header.append(headerHeading, actions);
      dialog.append(header, description, addRow, list, feedback);
      document.body.appendChild(dialog);
      dialog.addEventListener('close', () => dialog.remove(), { once: true });
      close.addEventListener('click', () => dialog.close());
      dialog.showModal();

      const selected = []; // Preserves the exact user-defined display order.
      const known = new Map();
      const colors = ['#4A90E2','#20C5D8','#54C27A','#A97CF4','#27B7C8',
        '#39B8F2','#79C7F2','#F29B6B','#E96AAE','#F3A65A'];
      let maxSelections = 64;
      let busy = false;

      const makeButton = (label, title, action, disabled) => {
        const button = document.createElement('button');
        button.type = 'button';
        button.className = 'secondary web-sonde-management-icon-button';
        button.textContent = label;
        button.title = title;
        button.setAttribute('aria-label', title);
        button.disabled = !!disabled;
        button.addEventListener('click', action);
        return button;
      };
      const redraw = () => {
        count.textContent = selected.length + ' / ' + maxSelections +
          ' ' + tr('dashboard.sondes.selected', 'sondes sélectionnées');
        list.replaceChildren();
        const activeIds = new Set(selected.map((item) => item.id));
        const oldChoice = Number(available.value);
        available.replaceChildren();
        const choices = [...known.entries()]
          .filter(([id]) => !activeIds.has(id))
          .sort((a, b) => a[1].localeCompare(b[1], 'fr', { sensitivity: 'base' }));
        for (const [id, label] of choices) {
          const option = document.createElement('option');
          option.value = String(id);
          option.textContent = label + ' (' + id + ')';
          available.appendChild(option);
        }
        if (choices.some(([id]) => id === oldChoice)) available.value = String(oldChoice);
        available.disabled = busy || !choices.length || selected.length >= maxSelections;
        add.disabled = available.disabled;
        selectAll.disabled = busy || !choices.length || selected.length >= maxSelections;
        selectNone.disabled = busy || !selected.length;
        save.disabled = busy || selected.length > maxSelections;

        if (!selected.length) {
          const empty = document.createElement('p');
          empty.className = 'status-card-summary';
          empty.textContent = tr('dashboard.sondes.noneSelected', 'Aucune sonde. Ajoutez une mesure ci-dessus.');
          list.appendChild(empty);
        }
        selected.forEach((item, index) => {
          const row = document.createElement('div');
          row.className = 'web-sonde-management-item';
          const header = document.createElement('div');
          header.className = 'web-sonde-management-item-header';
          const reference = document.createElement('strong');
          reference.textContent = (index + 1) + '. ' + (known.get(item.id) || 'Mesure ' + item.id);
          const controls = document.createElement('div');
          controls.className = 'web-sonde-management-order';
          controls.appendChild(makeButton('↑', 'Monter ' + reference.textContent, () => {
            [selected[index - 1], selected[index]] = [selected[index], selected[index - 1]];
            redraw();
          }, index === 0 || busy));
          controls.appendChild(makeButton('↓', 'Descendre ' + reference.textContent, () => {
            [selected[index], selected[index + 1]] = [selected[index + 1], selected[index]];
            redraw();
          }, index === selected.length - 1 || busy));
          controls.appendChild(makeButton('×', 'Retirer ' + reference.textContent, () => {
            selected.splice(index, 1);
            redraw();
          }, busy));
          header.append(reference, controls);

          const editor = document.createElement('div');
          editor.className = 'web-sonde-management-editor';
          const nameBox = document.createElement('label');
          nameBox.textContent = 'Nom affiché';
          const name = document.createElement('input');
          name.type = 'text';
          name.className = 'control-input';
          name.maxLength = 48;
          name.value = item.name;
          name.disabled = busy;
          name.addEventListener('input', () => { item.name = name.value; });
          nameBox.appendChild(name);

          const modeBox = document.createElement('label');
          modeBox.textContent = 'Affichage';
          const mode = document.createElement('select');
          mode.className = 'control-input';
          for (const [value, label] of webSondeDisplayModes) {
            const opt = document.createElement('option');
            opt.value = value;
            opt.textContent = label;
            mode.appendChild(opt);
          }
          mode.value = item.mode;
          mode.disabled = busy;
          const rangeBox = document.createElement('div');
          rangeBox.className = 'web-sonde-management-bounds';
          const makeBound = (caption, key) => {
            const box = document.createElement('label');
            box.textContent = caption;
            const input = document.createElement('input');
            input.type = 'number';
            input.step = 'any';
            input.className = 'control-input';
            input.placeholder = 'Auto';
            input.value = item[key] === null || item[key] === undefined ? '' : String(item[key]);
            input.disabled = busy;
            input.addEventListener('input', () => { item[key] = input.value.trim() === '' ? null : Number(input.value); });
            box.appendChild(input);
            return box;
          };
          rangeBox.append(makeBound('Minimum', 'min'), makeBound('Maximum', 'max'));
          const updateRangeVisibility = () => {
            rangeBox.hidden = mode.value === 'v';
          };
          mode.addEventListener('change', () => {
            item.mode = mode.value;
            updateRangeVisibility();
          });
          modeBox.appendChild(mode);
          updateRangeVisibility();

          const colorBox = document.createElement('label');
          colorBox.textContent = 'Couleur';
          const color = document.createElement('input');
          color.type = 'color';
          color.className = 'web-sonde-management-color';
          color.value = item.color;
          color.disabled = busy;
          color.setAttribute('aria-label', 'Couleur de ' + reference.textContent);
          color.addEventListener('input', () => { item.color = color.value; });
          colorBox.appendChild(color);
          editor.append(nameBox, modeBox, rangeBox, colorBox);
          row.append(header, editor);
          list.appendChild(row);
        });
      };
      const appendSelected = (id) => {
        if (!known.has(id) || selected.some((item) => item.id === id) || selected.length >= maxSelections) return;
        const slot = ((poolMeasureDomainState.sondes.sondeSlots || []).find((item) =>
          Number(item.runtimeUiId) === id)) || null;
        selected.push({
          id,
          name: String(slot && slot.label ? slot.label : known.get(id)).slice(0, 48),
          color: slot && isValidHexColor(slot.bgColor) ? slot.bgColor : colors[selected.length % colors.length],
          mode: 'a',
          min: null,
          max: null
        });
      };
      add.addEventListener('click', () => {
        appendSelected(Number(available.value));
        redraw();
      });
      selectAll.addEventListener('click', () => {
        [...known.keys()].forEach(appendSelected);
        redraw();
      });
      selectNone.addEventListener('click', () => {
        selected.length = 0;
        redraw();
      });

      try {
        const [settings, entries, dashboard, catalog] = await Promise.all([
          fetchOkJson('/api/runtime/web_sondes', { cache: 'no-store' },
            'lecture des sondes Web indisponible'),
          runtimeMeasureEntriesForDomain('sondes', false),
          fetchPoolDashboardSlots().catch(() => ({ slots: [] })),
          fetchOkJson('/api/data/values?sondes=1', { cache: 'no-store' }).catch(() => null)
        ]);
        maxSelections = Number.isInteger(Number(settings.max)) ? Number(settings.max) : 64;
        // Prefer DataStore friendly names when present; unit remains
        // a separate value on the dashboard and must not enter the name.
        // A value without a measurement yet (equipment switched off) can be
        // chosen too: its sonde shows no value until the device answers.
        (Array.isArray(catalog?.values) ? catalog.values : dataValueCatalog || []).forEach((item) => {
          if (!item || item.usable === false || !Array.isArray(item.runtime_ids)) return;
          const name = String(item.name || item.reference || '');
          item.runtime_ids.forEach((value) => {
            const id = Number(value);
            if (!Number.isInteger(id) || id <= 0 || id > 65535 || known.has(id)) return;
            known.set(id, name || ('Mesure ' + id));
          });
        });
        (entries || []).forEach((entry) => {
          const id = Number(entry && entry.id);
          if (!Number.isInteger(id) || id <= 0 || known.has(id)) return;
          known.set(id, runtimeMeasureDisplayLabel(entry));
        });
        const currentSlots = Array.isArray(dashboard.slots) ? dashboard.slots : [];
        const byId = new Map(currentSlots.map((slot) => [Number(slot.runtime_ui_id), slot]));
        const savedIds = Array.isArray(settings.ids)
          ? settings.ids.map(Number).filter((id) => Number.isInteger(id) && id > 0) : [];
        savedIds.forEach((id) => {
          if (!known.has(id)) {
            const slot = byId.get(id);
            known.set(id, slot && slot.label ? String(slot.label) : 'Runtime ID ' + id);
          }
          appendSelected(id);
          const selectedItem = selected[selected.length - 1];
          const slot = byId.get(id);
          if (selectedItem && slot && selectedItem.id === id) {
            if (slot.label) selectedItem.name = String(slot.label);
            if (isValidHexColor(slot.bg_color)) selectedItem.color = slot.bg_color;
          }
        });
        const presentation = Array.isArray(settings.presentation) ? settings.presentation : [];
        presentation.forEach((item) => {
          if (!Array.isArray(item) || (item.length !== 4 && item.length !== 6)) return;
          const selectedItem = selected.find((entry) => entry.id === Number(item[0]));
          if (!selectedItem) return;
          // Correct only the saved legacy default label. Leave all other
          // personalized sensor-card names and saved selections untouched.
          const savedName = String(item[1] || selectedItem.name);
          selectedItem.name = (selectedItem.id === 2206 && savedName === 'PSI'
            ? 'Water Pressure' : savedName).slice(0, 48);
          if (isValidHexColor(item[2])) selectedItem.color = item[2];
          if (webSondeDisplayModes.some(([mode]) => mode === item[3])) selectedItem.mode = item[3];
          if (item.length === 6 && Number.isFinite(item[4]) && Number.isFinite(item[5]) && item[5] > item[4]) {
            selectedItem.min = item[4];
            selectedItem.max = item[5];
          }
        });
        redraw();

        save.addEventListener('click', async () => {
          if (busy || selected.length > maxSelections) return;
          const encoding = new TextEncoder();
          for (const item of selected) {
            const name = item.name.trim();
            if (encoding.encode(name).length > 48) {
              feedback.textContent = 'Nom trop long (48 octets maximum) : ' + name;
              feedback.classList.add('is-error');
              return;
            }
            item.name = name;
            const both = item.min !== null && item.max !== null;
            if ((item.min === null) !== (item.max === null) || (both && (!Number.isFinite(item.min) || !Number.isFinite(item.max) || item.max <= item.min))) {
              feedback.textContent = 'Plage invalide pour ' + name + ' : renseignez Min et Max, avec Max > Min.';
              feedback.classList.add('is-error');
              return;
            }
          }
          busy = true;
          feedback.classList.remove('is-error');
          feedback.textContent = tr('dashboard.sondes.saving', 'Enregistrement…');
          close.disabled = true;
          redraw();
          try {
            const ids = selected.map((item) => item.id);
            const presentationJson = JSON.stringify(selected.map((item) =>
              item.min !== null && item.max !== null
                ? [item.id, item.name, item.color, item.mode, item.min, item.max]
                : [item.id, item.name, item.color, item.mode]));
            await fetchOkJson('/api/runtime/web_sondes', createFormPostOptions({
              ids: ids.join(','),
              presentation: presentationJson
            }), 'enregistrement des sondes Web impossible');
            invalidatePoolDashboardSlots();
            await loadPoolMeasureDomain('sondes', true);
            dialog.close();
          } catch (err) {
            feedback.textContent = String(err);
            feedback.classList.add('is-error');
          } finally {
            busy = false;
            close.disabled = false;
            redraw();
          }
        });
      } catch (err) {
        count.textContent = '';
        feedback.textContent = String(err);
        feedback.classList.add('is-error');
      }
    }

    function poolSondeRangeFromEntry(entry) {
      if (entry && Number.isInteger(Number(entry.dataValueId))) {
        const configured = dataValueCatalog.find(value => Number(value.id) === Number(entry.dataValueId));
        if (configured) {
          return configured.has_display_range === true && Number.isFinite(Number(configured.display_min)) &&
            Number.isFinite(Number(configured.display_max)) && Number(configured.display_max) > Number(configured.display_min)
            ? { min: Number(configured.display_min), max: Number(configured.display_max) }
            : null;
        }
        return null;
      }
      return null;
    }

    function enrichPoolSondeSlotsWithRanges(slots, entries) {
      const entriesById = new Map();
      (entries || []).forEach((entry) => {
        const id = Number(entry && entry.id);
        if (Number.isFinite(id)) entriesById.set(id, entry);
      });
      return (slots || []).map((slot) => {
        const entry = entriesById.get(Number(slot && slot.runtimeUiId));
        const next = Object.assign({}, slot, { key: entry ? String(entry.key || '') : '' });
        let range = entry ? poolSondeRangeFromEntry(entry) : null;
        if (!range) {
          const value = dataValueCatalog.find((item) => Array.isArray(item.runtime_ids) &&
            item.runtime_ids.some((id) => Number(id) === Number(slot && slot.runtimeUiId)));
          if (value && value.has_display_range === true &&
              Number.isFinite(Number(value.display_min)) &&
              Number.isFinite(Number(value.display_max)) &&
              Number(value.display_max) > Number(value.display_min)) {
            range = { min: Number(value.display_min), max: Number(value.display_max) };
          }
        }
        return next.rangeMin !== null && next.rangeMax !== null && next.rangeMax > next.rangeMin
          ? next : (range ? Object.assign(next, { rangeMin: range.min, rangeMax: range.max }) : next);
      });
    }

    async function fetchPoolAlarmSlots() {
      const data = await fetchPoolDashboardSlots();
      const slots = Array.isArray(data && data.alarm_slots) ? data.alarm_slots : [];
      return slots
        .map((slot) => {
          const idx = Number(slot && slot.slot);
          return {
            slot: Number.isFinite(idx) ? idx : 999,
            alarmId: Number.isFinite(Number(slot && slot.alarm_id)) ? Number(slot.alarm_id) : 0,
            label: String(slot && slot.label ? slot.label : '').trim(),
            enabled: !!(slot && slot.enabled),
            available: !!(slot && slot.available),
            latched: !!(slot && slot.latched),
            resettable: !!(slot && slot.resettable),
            conditionKnown: !!(slot && slot.condition_known),
            conditionTrue: !!(slot && slot.condition_true),
            sinceMs: slot && slot.since_ms !== null && slot.since_ms !== undefined && Number.isFinite(Number(slot.since_ms))
              ? Number(slot.since_ms)
              : null
          };
        })
        .sort((a, b) => a.slot - b.slot)
        .slice(0, 8);
    }

    function runtimeMeasureDisplayLabel(entry) {
      return entry.label || entry.key || String(entry.id);
    }

    function isPoolDashboardGroupEntry(entry) {
      if (!entry || String(entry.domain || '').trim().toLowerCase() !== 'sondes') return false;
      return String(entry.group || '').trim().localeCompare('Dashboard', 'fr', { sensitivity: 'base' }) === 0;
    }

    function isPoolSondesGroupKey(domainKey, groupKey) {
      return String(domainKey || '').trim().toLowerCase() === 'sondes'
        && String(groupKey || '').trim().localeCompare('Sondes', 'fr', { sensitivity: 'base' }) === 0;
    }

    function isValidHexColor(color) {
      return /^#[0-9A-Fa-f]{6}$/.test(String(color || '').trim());
    }

    function splitPoolSondeValue(slot) {
      const unit = String(slot && slot.unit ? slot.unit : '').trim();
      const valueRaw = String(slot && slot.value ? slot.value : '').trim();
      const available = !!(slot && slot.available);
      if (!available) return { value: '--', unit: '' };
      if (!valueRaw) return { value: '-', unit: '' };
      if (!unit) return { value: valueRaw, unit: '' };

      const suffix = ' ' + unit;
      if (valueRaw.length > suffix.length && valueRaw.endsWith(suffix)) {
        return {
          value: valueRaw.slice(0, valueRaw.length - suffix.length).trim(),
          unit: unit
        };
      }
      return { value: valueRaw, unit: unit };
    }

    // Reuse a single observer: the dashboard replaces its grid during refreshes.
    let activeSondeGridObserver = null;
    let activeSondeGrid = null;
    let activeSondeGridWidth = 0;
    function observePoolSondeGrid(grid) {
      if (typeof ResizeObserver !== 'function') return;
      if (!activeSondeGridObserver) {
        activeSondeGridObserver = new ResizeObserver((entries) => {
          for (const entry of entries) {
            if (entry.target !== activeSondeGrid || !entry.target.isConnected) continue;
            const width = entry.contentRect.width;
            if (!(width > 0) || Math.abs(width - activeSondeGridWidth) < 1) continue;
            activeSondeGridWidth = width;
            // Width changes can wrap a title on mobile; measure the tallest
            // natural card again without carrying over the previous fixed row.
            entry.target.style.removeProperty('--sonde-card-height');
            requestAnimationFrame(() => sizePoolSondeCards(entry.target));
          }
        });
      }
      activeSondeGridObserver.disconnect();
      activeSondeGrid = grid;
      activeSondeGridWidth = grid.clientWidth;
      activeSondeGridObserver.observe(grid);
    }

    // One shared size for every visible Web sonde. Measure the complete (unclipped)
    // labels and metrics, rather than the ellipsized card width.
    function sizePoolSondeCards(grid) {
      if (!grid || !grid.isConnected || typeof getComputedStyle !== 'function') return;
      const cards = Array.from(grid.querySelectorAll('.status-sonde-slot'));
      if (!cards.length) return;
      const canvas = document.createElement('canvas');
      const context = canvas.getContext('2d');
      if (!context) return;
      const measure = (node) => {
        if (!node) return 0;
        const style = getComputedStyle(node);
        context.font = style.font || [style.fontStyle, style.fontWeight, style.fontSize, style.fontFamily].join(' ');
        const label = String(node.textContent || '');
        const spacing = parseFloat(style.letterSpacing);
        return context.measureText(label).width +
          (Number.isFinite(spacing) ? Math.max(0, label.length - 1) * spacing : 0);
      };
      let commonWidth = 164; // Floor only; long names and values still determine the real width.
      for (const card of cards) {
        const name = card.querySelector('.status-sonde-slot-title');
        const number = card.querySelector('.status-sonde-slot-value');
        const unit = card.querySelector('.status-sonde-slot-unit');
        const metric = measure(number) + (unit ? measure(unit) + 3 : 0);
        const title = measure(name);
        const style = getComputedStyle(card);
        const chrome = (parseFloat(style.paddingLeft) || 0) +
          (parseFloat(style.paddingRight) || 0) + 2;
        // A dial stacks name and value; bar and value cards keep them side by side.
        // A graphic card puts its 56 px drawing right of the stacked name and value.
        const content = card.classList.contains('is-dial')
          ? Math.max(142, title + 5, metric + 5)
          : card.classList.contains('is-graphic')
            ? 56 + 10 + Math.max(title, metric) + 6
            : title + metric + 6;
        commonWidth = Math.max(commonWidth, Math.ceil(content + chrome + 3));
        const limits = card.querySelectorAll('.status-sonde-slot-range-values span, .status-sonde-slot-dial-ends span');
        if (limits.length === 2) {
          commonWidth = Math.max(commonWidth,
            Math.ceil(measure(limits[0]) + measure(limits[1]) + chrome + 12));
        }
      }
      grid.style.setProperty('--sonde-card-width', commonWidth + 'px');

      // Always release the previous shared height before reading intrinsic sizes.
      // Otherwise a previously tall card can keep every tile unnecessarily tall
      // when a value or its friendly name becomes shorter.
      grid.style.removeProperty('--sonde-card-height');
      // Reflow once at the shared width, then take the tallest natural card.
      // This also accounts for names that wrap when the parent becomes narrow.
      let commonHeight = 0;
      for (const card of cards) {
        const rect = card.getBoundingClientRect();
        const style = getComputedStyle(card);
        const bottomPadding = parseFloat(style.paddingBottom) || 0;
        let bottom = 0;
        for (const child of card.children) {
          bottom = Math.max(bottom, child.getBoundingClientRect().bottom - rect.top);
        }
        commonHeight = Math.max(commonHeight,
          card.scrollHeight, Math.ceil(bottom + bottomPadding));
      }
      grid.style.setProperty('--sonde-card-height', Math.ceil(Math.max(58, commonHeight)) + 'px');
    }

    // Two-state sensor values: a number other than 0, or an "on" word.
    function sondeValueIsActive(text) {
      const raw = String(text || '').trim().toLowerCase();
      const number = Number(raw.replace(',', '.'));
      if (raw !== '' && Number.isFinite(number)) return number !== 0;
      return ['on', 'true', 'oui', 'yes', 'actif', 'active', 'ouvert', 'open'].includes(raw);
    }

    function buildSondeLampGraphic(label, active) {
      const svgNS = 'http://www.w3.org/2000/svg';
      const lamp = document.createElement('div');
      lamp.className = 'status-sonde-slot-lamp';
      lamp.setAttribute('role', 'img');
      lamp.setAttribute('aria-label', label + ' : ' + (active
        ? tr('dashboard.sondes.active', 'Actif') : tr('dashboard.sondes.inactive', 'Inactif')));
      const svg = document.createElementNS(svgNS, 'svg');
      svg.setAttribute('viewBox', '0 0 64 64');
      svg.setAttribute('aria-hidden', 'true');
      const halo = document.createElementNS(svgNS, 'circle');
      halo.setAttribute('class', 'status-sonde-slot-lamp-halo');
      const dot = document.createElementNS(svgNS, 'circle');
      dot.setAttribute('class', 'status-sonde-slot-lamp-dot');
      for (const circle of [halo, dot]) {
        circle.setAttribute('cx', '32');
        circle.setAttribute('cy', '32');
        circle.setAttribute('r', '13');
      }
      svg.append(halo, dot);
      lamp.appendChild(svg);
      return lamp;
    }

    // Propeller inside a ring filled from the range minimum to its maximum; it
    // turns faster as the value rises and stops at 0, below the range or
    // without a measurement.
    function buildSondeFanGraphic(label, progress, spinning, range) {
      const svgNS = 'http://www.w3.org/2000/svg';
      const fan = document.createElement('div');
      fan.className = 'status-sonde-slot-fan';
      fan.setAttribute('role', 'progressbar');
      fan.setAttribute('aria-label', label);
      if (range) {
        fan.setAttribute('aria-valuemin', String(range[0]));
        fan.setAttribute('aria-valuemax', String(range[1]));
      }
      const svg = document.createElementNS(svgNS, 'svg');
      svg.setAttribute('viewBox', '0 0 64 64');
      svg.setAttribute('aria-hidden', 'true');
      const ring = (className) => {
        const circle = document.createElementNS(svgNS, 'circle');
        circle.setAttribute('class', className);
        circle.setAttribute('cx', '32');
        circle.setAttribute('cy', '32');
        circle.setAttribute('r', '28');
        return circle;
      };
      const track = ring('status-sonde-slot-fan-track');
      const fill = ring('status-sonde-slot-fan-fill');
      fill.setAttribute('pathLength', '100');
      fill.setAttribute('stroke-dasharray', (progress * 100).toFixed(2) + ' 100');
      fill.setAttribute('transform', 'rotate(-90 32 32)');
      const rotor = document.createElementNS(svgNS, 'g');
      rotor.setAttribute('class', 'status-sonde-slot-fan-rotor' + (spinning ? ' is-spinning' : ''));
      // One turn takes 2.4 s at the range minimum, 0.3 s at its maximum.
      if (spinning) rotor.style.animationDuration = (2.4 - 2.1 * progress).toFixed(2) + 's';
      for (const angle of [0, 90, 180, 270]) {
        const blade = document.createElementNS(svgNS, 'ellipse');
        blade.setAttribute('cx', '32');
        blade.setAttribute('cy', '22');
        blade.setAttribute('rx', '4.5');
        blade.setAttribute('ry', '9');
        if (angle) blade.setAttribute('transform', 'rotate(' + angle + ' 32 32)');
        rotor.appendChild(blade);
      }
      const hub = document.createElementNS(svgNS, 'circle');
      hub.setAttribute('class', 'status-sonde-slot-fan-hub');
      hub.setAttribute('cx', '32');
      hub.setAttribute('cy', '32');
      hub.setAttribute('r', '3.5');
      rotor.appendChild(hub);
      svg.append(track, fill, rotor);
      fan.appendChild(svg);
      return fan;
    }

    function buildPoolSondeSlotsGrid(slots) {
      const activeSlots = Array.isArray(slots)
        ? slots.filter((slot) => slot && slot.enabled === true &&
            Number.isInteger(Number(slot.slot)) && Number(slot.slot) >= 0 && Number(slot.slot) < 64)
          .sort((a, b) => Number(a.slot) - Number(b.slot))
        : [];
      const grid = document.createElement('div');
      grid.className = 'status-sonde-slot-grid';

      if (!activeSlots.length) {
        const empty = document.createElement('p');
        empty.className = 'status-card-summary';
        empty.textContent = tr('dashboard.sondes.noneEnabled', 'Aucune sonde sélectionnée. Utilisez « Gérer » pour choisir les mesures.');
        grid.appendChild(empty);
        return grid;
      }

      for (const slot of activeSlots) {
        const tile = document.createElement('div');
        tile.className = 'status-sonde-slot';
        const available = !!(slot && slot.enabled !== false && slot.available);
        if (!available) tile.classList.add('is-empty');

        const color = slot && isValidHexColor(slot.bgColor) ? slot.bgColor : '';
        if (color) tile.style.setProperty('--sonde-color', color);
        const display = splitPoolSondeValue(slot);
        const numericValue = Number(String(display.value).replace(',', '.'));
        const rangeMin = slot && slot.rangeMin !== null && slot.rangeMin !== undefined ? Number(slot.rangeMin) : NaN;
        const rangeMax = slot && slot.rangeMax !== null && slot.rangeMax !== undefined ? Number(slot.rangeMax) : NaN;
        const hasRange = Number.isFinite(rangeMin) && Number.isFinite(rangeMax) && rangeMax > rangeMin;
        const unitSuffix = display.unit ? ' ' + display.unit : '';

        const head = document.createElement('div');
        head.className = 'status-sonde-slot-head';
        const title = document.createElement('span');
        title.className = 'status-sonde-slot-title';
        title.textContent = slot && slot.label ? slot.label : 'Mesure';
        const metric = document.createElement('span');
        metric.className = 'status-sonde-slot-metric';
        const value = document.createElement('span');
        value.className = 'status-sonde-slot-value';
        value.textContent = display.value || '-';
        metric.appendChild(value);
        if (display.unit) {
          const unit = document.createElement('span');
          unit.className = 'status-sonde-slot-unit';
          unit.textContent = display.unit;
          metric.appendChild(unit);
        }
        head.appendChild(title);
        head.appendChild(metric);
        tile.appendChild(head);

        if (slot.displayMode === 'l') {
          // Read-only two-state sensor (PIR, contact...): a lamp, not a switch.
          const active = available && sondeValueIsActive(display.value);
          value.textContent = available
            ? (active ? tr('dashboard.sondes.active', 'Actif') : tr('dashboard.sondes.inactive', 'Inactif'))
            : (display.value || '-');
          metric.querySelectorAll('.status-sonde-slot-unit').forEach((node) => node.remove());
          tile.classList.add('is-graphic', 'is-lamp');
          if (active) tile.classList.add('is-active');
          tile.appendChild(buildSondeLampGraphic(title.textContent, active));
        } else if (slot.displayMode === 'f') {
          tile.classList.add('is-graphic', 'is-fan');
          const progress = available && Number.isFinite(numericValue) && hasRange
            ? Math.max(0, Math.min(1, (numericValue - rangeMin) / (rangeMax - rangeMin))) : 0;
          const spinning = available && Number.isFinite(numericValue) && numericValue > 0 &&
            (!hasRange || numericValue > rangeMin);
          tile.appendChild(buildSondeFanGraphic(title.textContent, progress, spinning,
            hasRange ? [rangeMin, rangeMax] : null));
        } else if (hasRange && slot.displayMode !== 'v') {
        if (slot.displayMode === 'c') {
          tile.classList.add('is-dial');
          const dial = document.createElement('div');
          dial.className = 'status-sonde-slot-dial';
          dial.setAttribute('role', 'progressbar');
          dial.setAttribute('aria-label', title.textContent);
          dial.setAttribute('aria-valuemin', String(rangeMin));
          dial.setAttribute('aria-valuemax', String(rangeMax));
          const progress = available && Number.isFinite(numericValue)
            ? Math.max(0, Math.min(1, (numericValue - rangeMin) / (rangeMax - rangeMin))) : 0;
          if (available && Number.isFinite(numericValue)) dial.setAttribute('aria-valuenow', String(numericValue));
          const svgNS = 'http://www.w3.org/2000/svg';
          const svg = document.createElementNS(svgNS, 'svg');
          // Keep the exact original path and width. Crop only 15 SVG units
          // of empty space BELOW the arc (12px at the standard 128px width):
          // its curve is not zoomed or reshaped, but card height stays tight.
          svg.setAttribute('viewBox', '0 0 160 90');
          svg.setAttribute('aria-hidden', 'true');
          const path = document.createElementNS(svgNS, 'path');
          const d = 'M 15 85 A 65 65 0 0 1 145 85';
          path.setAttribute('d', d);
          path.setAttribute('class', 'status-sonde-slot-dial-track');
          const filled = document.createElementNS(svgNS, 'path');
          filled.setAttribute('d', d);
          filled.setAttribute('class', 'status-sonde-slot-dial-fill');
          filled.setAttribute('pathLength', '100');
          filled.setAttribute('stroke-dasharray', (progress * 100).toFixed(2) + ' 100');
          svg.append(path, filled);
          dial.appendChild(svg);
          const ends = document.createElement('div');
          ends.className = 'status-sonde-slot-dial-ends';
          const minEl = document.createElement('span');
          const maxEl = document.createElement('span');
          minEl.textContent = formatRuntimeFloatValue(rangeMin, null);
          maxEl.textContent = formatRuntimeFloatValue(rangeMax, null);
          ends.append(minEl, maxEl);
          dial.appendChild(ends);
          tile.appendChild(dial);
        } else {
        tile.classList.add('is-bar');
        const range = document.createElement('div');
        range.className = 'status-sonde-slot-range';
        range.setAttribute('role', 'progressbar');
        range.setAttribute('aria-label', title.textContent);
        if (hasRange) {
          range.setAttribute('aria-valuemin', String(rangeMin));
          range.setAttribute('aria-valuemax', String(rangeMax));
        }
        const fill = document.createElement('span');
        fill.className = 'status-sonde-slot-range-fill';
        if (available && Number.isFinite(numericValue) && hasRange) {
          const progress = Math.max(0, Math.min(100, ((numericValue - rangeMin) / (rangeMax - rangeMin)) * 100));
          fill.style.width = progress.toFixed(2) + '%';
          range.setAttribute('aria-valuenow', String(numericValue));
          range.title = String(rangeMin) + unitSuffix + ' – ' + String(rangeMax) + unitSuffix;
        } else {
          fill.style.width = '0%';
        }
        range.appendChild(fill);
        tile.appendChild(range);

        if (hasRange) {
          const rangeValues = document.createElement('div');
          rangeValues.className = 'status-sonde-slot-range-values';
          const minEl = document.createElement('span');
          minEl.className = 'status-sonde-slot-range-min';
          minEl.textContent = formatRuntimeFloatValue(rangeMin, null);
          const maxEl = document.createElement('span');
          maxEl.className = 'status-sonde-slot-range-max';
          maxEl.textContent = formatRuntimeFloatValue(rangeMax, null);
          rangeValues.appendChild(minEl);
          rangeValues.appendChild(maxEl);
          tile.appendChild(rangeValues);
        }
        }
        } else {
          // Values without a usable range keep their compact one-line layout.
          tile.classList.add('is-value');
        } // Gauge only when a configured range exists; no empty bar for simple values.
        grid.appendChild(tile);
      }

      if (typeof requestAnimationFrame === 'function') {
        requestAnimationFrame(() => {
          if (!grid.isConnected) return;
          sizePoolSondeCards(grid);
          observePoolSondeGrid(grid);
          // A Web font may arrive after the initial paint. Recalculate once it
          // is ready, so the complete friendly names remain visible.
          if (document.fonts && document.fonts.ready) {
            document.fonts.ready.then(() => {
              if (grid.isConnected) sizePoolSondeCards(grid);
            });
          }
        });
      }
      return grid;
    }

    function runtimeMeasureResolvedLabel(entry, options) {
      const opts = options && typeof options === 'object' ? options : {};
      if (typeof opts.displayLabelResolver === 'function') {
        const resolved = String(opts.displayLabelResolver(entry) || '').trim();
        if (resolved) return resolved;
      }
      return runtimeMeasureDisplayLabel(entry);
    }

    function formatRuntimeFloatValue(value, decimals) {
      const n = Number(value);
      if (!Number.isFinite(n)) return '-';
      if (decimals !== null) {
        return n.toFixed(decimals);
      }
      const rounded = Math.round(n * 1000) / 1000;
      const text = rounded.toFixed(3).replace(/(?:\.0+|(\.\d*?)0+)$/, '$1');
      return text === '-0' ? '0' : text;
    }

    function formatRuntimeMeasureValue(entry, runtimeValue) {
      if (!runtimeValue || runtimeValue.status === 'not_found' || runtimeValue.status === 'unavailable') {
        return 'Indisponible';
      }

      const display = runtimeMeasureDisplayKind(entry);
      const type = String(entry.type || runtimeValue.type || '');
      const unit = entry.unit ? String(entry.unit) : '';
      const responsePrecision = Number.isFinite(Number(runtimeValue.precision)) ? Number(runtimeValue.precision) : null;
      const decimals = responsePrecision !== null
        ? responsePrecision
        : (Number.isFinite(Number(entry.decimals)) ? Number(entry.decimals) : null);
      const rawValue = runtimeValue.value;

      if (display === 'time' && Number.isFinite(Number(rawValue))) {
        return formatRuntimeDurationMs(Number(rawValue));
      }
      if (type === 'bool') {
        return rawValue ? 'Actif' : 'Arret';
      }
      if ((type === 'float' || type === 'double') && Number.isFinite(Number(rawValue))) {
        const value = Number(rawValue);
        const text = formatRuntimeFloatValue(value, decimals);
        return unit ? (text + ' ' + unit) : text;
      }
      if ((type === 'int32' || type === 'uint32' || type === 'enum') && Number.isFinite(Number(rawValue))) {
        if (type === 'enum' && entry.enum && typeof entry.enum === 'object') {
          const enumKey = String(Number(rawValue));
          if (Object.prototype.hasOwnProperty.call(entry.enum, enumKey)) {
            return String(entry.enum[enumKey]);
          }
        }
        const text = String(Number(rawValue));
        return unit ? (text + ' ' + unit) : text;
      }
      if (type === 'string') {
        const text = (rawValue === null || rawValue === undefined || rawValue === '') ? '-' : String(rawValue);
        return unit ? (text + ' ' + unit) : text;
      }
      if (rawValue === null || rawValue === undefined || rawValue === '') return '-';
      return unit ? (String(rawValue) + ' ' + unit) : String(rawValue);
    }

    function runtimeMeasureDisplayKind(entry) {
      const explicit = String(entry && entry.display ? entry.display : '').trim();
      if (explicit === 'gauge' || explicit === 'circ-gauge') return 'threshold';
      if (explicit === 'threshold' || explicit === 'horiz-gauge' || explicit === 'badge' || explicit === 'boolean' || explicit === 'time' || explicit === 'value' || explicit === 'flags') {
        return explicit;
      }
      return String(entry && entry.type ? entry.type : '') === 'bool' ? 'boolean' : 'value';
    }

    function runtimeMeasureDisplayConfig(entry) {
      return (entry && entry.displayConfig && typeof entry.displayConfig === 'object' && !Array.isArray(entry.displayConfig))
        ? entry.displayConfig
        : {};
    }

    function buildRuntimeMeasureThresholdNode(entry, runtimeValue) {
      const displayConfig = runtimeMeasureDisplayConfig(entry);
      let bands = [];
      let min = Number(displayConfig.min);
      let max = Number(displayConfig.max);
      if (displayConfig.bands && typeof displayConfig.bands === 'object' && !Array.isArray(displayConfig.bands)) {
        bands = createFlowFiveZoneBands(displayConfig.bands);
        if (!Number.isFinite(min)) min = Number(displayConfig.bands.min);
        if (!Number.isFinite(max)) max = Number(displayConfig.bands.max);
      } else if (Array.isArray(displayConfig.bands)) {
        bands = displayConfig.bands;
      }
      const configured = dataValueCatalog.find(value => Number(value.id) === Number(entry && entry.dataValueId));
      if (configured) {
        if (configured.has_display_range === true) {
          min = Number(configured.display_min);
          max = Number(configured.display_max);
        } else {
          return null;
        }
      }
      if (!Number.isFinite(min) || !Number.isFinite(max) || max <= min) {
        return null;
      }

      const value = (!runtimeValue || runtimeValue.status === 'not_found' || runtimeValue.status === 'unavailable')
        ? null
        : runtimeValue.value;

      return buildFlowThresholdValueNode({
        value: value,
        min: min,
        max: max,
        unit: entry.unit ? String(entry.unit) : '',
        decimals: Number.isFinite(Number(entry.decimals)) ? Number(entry.decimals) : 0,
        bands: bands
      });
    }

    function buildRuntimeMeasureHorizGaugeNode(entry, runtimeValue) {
      const hasValue = !!runtimeValue && runtimeValue.status !== 'not_found' && runtimeValue.status !== 'unavailable' &&
        Number.isFinite(Number(runtimeValue.value));
      return buildFlowRssiGauge(hasValue ? Number(runtimeValue.value) : null, hasValue);
    }

    function buildRuntimeMeasureBooleanNode(entry, runtimeValue, options) {
      const displayConfig = runtimeMeasureDisplayConfig(entry);
      const opts = options && typeof options === 'object' ? options : {};
      const value = (!runtimeValue || runtimeValue.status === 'not_found' || runtimeValue.status === 'unavailable')
        ? null
        : (typeof runtimeValue.value === 'boolean' ? runtimeValue.value : null);
      const stateKnown = typeof value === 'boolean';
      const booleanTexts = (opts.booleanTexts && typeof opts.booleanTexts === 'object') ? opts.booleanTexts : {};
      const action = runtimeMeasureSwitchAction(entry);
      const actionKey = action ? runtimeActionKey(entry, action) : '';

      const tile = buildDashboardDualStateTile(
        String(runtimeMeasureResolvedLabel(entry, opts) || 'Etat'),
        value,
        {
          activeText: booleanTexts.activeText || displayConfig.activeText,
          inactiveText: booleanTexts.inactiveText || displayConfig.inactiveText,
          unknownText: booleanTexts.unknownText || displayConfig.unknownText,
          action: action,
          pending: !!actionKey && runtimeActionBusyKey === actionKey,
          sinceMs: runtimeValue && Number.isFinite(Number(runtimeValue.since_ms)) ? Number(runtimeValue.since_ms) : null,
          disabled: !stateKnown,
          locked: !!runtimeActionBusyKey && runtimeActionBusyKey !== actionKey,
          feedback: actionKey ? runtimeActionFeedback.get(actionKey) : null,
          control: runtimeValue && runtimeValue.control,
          iconKind: runtimeBooleanIconKind(entry),
          switchOnly: !!opts.switchOnly,
          onOpen: opts.onOpen,
          openLabel: opts.openLabel,
          onAction: action
            ? (requested) => runtimeValue?.control?.control_automatic && opts.onOpen
              ? opts.onOpen(tile)
              : executeRuntimeAction(entry, action, requested)
            : null
        }
      );
      tile.dataset.runtimeValueId = String(Number(entry.id));
      return tile;
    }

    // Presentation registry: maps stable runtime keys to the icon drawn on the
    // dashboard boolean tiles (equipment and modes).
    function runtimeBooleanIconKind(entry) {
      const icons = {
        'pool.filtration_on': 'waves',
        'pool.ph_pump_on': 'flask',
        'pool.chlorine_pump_on': 'drop',
        'pool.robot_on': 'robot',
        'pool.fill_pump_on': 'fill',
        'pool.chlorine_generator_on': 'bolt',
        'pool.lights_on': 'light',
        'pool.heater_on': 'thermometer',
        'pool.operating_mode': 'tune'
      };
      return icons[String(entry && entry.key || '')] || 'equipment';
    }

    function runtimeMeasureSwitchAction(entry) {
      const actions = Array.isArray(entry && entry.actions) ? entry.actions : [];
      return actions.find((action) => {
        const input = action && action.input && typeof action.input === 'object' ? action.input : {};
        return action && action.presentation === 'switch' && input.type === 'bool';
      }) || null;
    }

    function runtimeActionKey(entry, action, inputValue, targetValue) {
      const base = String(Number(entry && entry.id)) + ':' + String(action && action.id ? action.id : '');
      if (targetValue !== undefined) return base + ':' + String(targetValue);
      return action && action.presentation === 'button' && inputValue !== undefined
        ? base + ':' + String(inputValue)
        : base;
    }

    async function refreshRuntimeActionDialog(domains) {
      const current = runtimeActionDialogRefresh;
      if (current && domains.includes(current.domain)) await current.refresh();
    }

    function runtimeActionRefreshDomains(entry, action) {
      const declared = Array.isArray(action && action.refreshDomains) ? action.refreshDomains : [];
      const domains = declared
        .map((domain) => normalizeRuntimeMeasureDomainKey(domain))
        .filter((domain, index, all) => !!domain && all.indexOf(domain) === index);
      const entryDomain = normalizeRuntimeMeasureDomainKey(entry && entry.domain);
      if (!domains.length && entryDomain) domains.push(entryDomain);
      return domains;
    }

    function setRuntimeActionFeedback(actionKey, message) {
      const revision = Date.now();
      runtimeActionFeedback.set(actionKey, { message: String(message || ''), revision: revision });
      setTimeout(() => {
        const current = runtimeActionFeedback.get(actionKey);
        if (!current || current.revision !== revision) return;
        runtimeActionFeedback.delete(actionKey);
        refreshPoolMeasuresView();
      }, 7000);
    }

    function actuatorControlLabel(control, showGuided = true) {
      if (!control || !control.override_supported) return '';
      switch (control.control_mode) {
        case 'forced': {
          const seconds = Math.max(0, Number(control.override_remaining_s) || 0);
          const remaining = Math.floor(seconds / 60) + ':' + String(seconds % 60).padStart(2, '0');
          return '✋ ' + (control.override_value
            ? tr('override.on', 'Marche forcée') : tr('override.off', 'Arrêt forcé')) + ' · ' + remaining;
        }
        case 'waiting_time': return '✋ ' + tr('override.waiting', 'Reprise en attente de l’heure');
        case 'persistence_error': return tr('override.saveError', 'Forçage interrompu — sauvegarde en échec');
        default: return showGuided ? tr('override.guided', 'Guidé') : '';
      }
    }

    async function executeRuntimeAction(entry, action, inputValue, targetValue) {
      const actionKey = runtimeActionKey(entry, action, inputValue, targetValue);
      if (!actionKey || runtimeActionBusyKey) return false;

      runtimeActionBusyKey = actionKey;
      runtimeActionFeedback.delete(actionKey);
      refreshPoolMeasuresView();

      try {
        const body = new URLSearchParams();
        body.set('runtime_id', String(Number(entry.id)));
        body.set('action_id', String(action.id));
        if (action.input && action.input.type !== 'none') {
          body.set('input', String(inputValue));
        }
        if (action.target) body.set('target', String(targetValue));
        const response = await fetchWithBusyRetry('/api/runtime/action', {
          method: 'POST',
          headers: { 'Content-Type': 'application/x-www-form-urlencoded;charset=UTF-8' },
          body: body.toString()
        });
        const data = await response.json().catch(() => ({}));
        if (!response.ok || !data || data.ok !== true) {
          throw new Error(
            extractApiErrorMessage(data, '') || tr('dashboard.action.error', 'Commande refusée')
          );
        }

        const refreshDomains = runtimeActionRefreshDomains(entry, action);
        // A runtime command can change both PoolLogic's operating mode and its
        // safety conditions. Always discard the shared dashboard snapshot so
        // the overview and its alarm text are rebuilt from the post-command
        // state, even when the action only declares mode/equipment domains.
        invalidatePoolDashboardSlots();
        const refreshTasks = refreshDomains
          .map((domain) => loadPoolMeasureDomain(domain, false));
        refreshTasks.push(refreshPoolOverview(false));
        await Promise.allSettled(refreshTasks);
        return true;
      } catch (err) {
        const detail = err && err.message ? err.message : String(err);
        setRuntimeActionFeedback(
          actionKey,
          tr('dashboard.action.errorDetail', 'Commande refusée : {error}').replace('{error}', detail)
        );
        return false;
      } finally {
        runtimeActionBusyKey = '';
        refreshPoolMeasuresView();
      }
    }

    function buildRuntimeActionDialogButton(entry) {
      const config = runtimeMeasureDisplayConfig(entry).actionDialog;
      if (!config) return null;
      const button = document.createElement('button');
      button.type = 'button';
      button.className = 'secondary runtime-action-dialog-trigger';
      button.textContent = config.buttonText;
      button.dataset.runtimeDialogId = String(entry.id);
      button.setAttribute('aria-haspopup', 'dialog');
      button.disabled = !!runtimeActionBusyKey;
      button.addEventListener('click', () => openRuntimeActionDialog(entry, config, button));
      return button;
    }

    function runtimeCounterValue(target, key) {
      return key.split('.').reduce((value, part) =>
        value && typeof value === 'object' ? value[part] : null, target);
    }

    function formatRuntimeCounterDuration(seconds) {
      if (typeof seconds !== 'number' || !Number.isFinite(seconds) || seconds < 0) return '—';
      const total = Math.floor(seconds);
      return [Math.floor(total / 3600), Math.floor(total % 3600 / 60), total % 60]
        .map((value) => String(value).padStart(2, '0')).join(':');
    }

    function formatRuntimeCounterVolume(ml) {
      if (typeof ml !== 'number' || !Number.isFinite(ml) || ml < 0) return '—';
      return ml.toLocaleString(document.documentElement.lang || 'fr',
        { minimumFractionDigits: 1, maximumFractionDigits: 1 }) + ' mL';
    }

    function buildRuntimeActionIcon(kind) {
      const paths = {
        waves: ['M3 7c3-4 6 4 9 0s6 4 9 0', 'M3 12c3-4 6 4 9 0s6 4 9 0', 'M3 17c3-4 6 4 9 0s6 4 9 0'],
        drop: ['M12 3S5 11 5 15a7 7 0 0 0 14 0c0-4-7-12-7-12Z'],
        flask: ['M9 3h6M10 3v6L5 18a2 2 0 0 0 2 3h10a2 2 0 0 0 2-3l-5-9V3', 'M8 15h8'],
        robot: ['M12 3v4M9 4v3M15 4v3', 'M7 9h10a4 4 0 0 1 4 4v4a3 3 0 0 1-3 3H6a3 3 0 0 1-3-3v-4a4 4 0 0 1 4-4Z', 'M8 14h.01M16 14h.01M9 17h6'],
        fill: ['M12 3v8M8 7l4-4 4 4', 'M3 15c3-4 6 4 9 0s6 4 9 0', 'M3 20c3-4 6 4 9 0s6 4 9 0'],
        bolt: ['m13 2-9 12h7l-1 8 10-13h-7l1-7Z'],
        light: ['M9 18h6M10 21h4', 'M8 15a7 7 0 1 1 8 0c-1 1-1 2-1 3H9c0-1 0-2-1-3Z'],
        thermometer: ['M9 5a3 3 0 0 1 6 0v9a5 5 0 1 1-6 0V5Z', 'M12 7v10', 'M12 17a1 1 0 1 0 0 2 1 1 0 0 0 0-2Z'],
        snow: ['M12 3v18', 'M4.2 7.5l15.6 9', 'M19.8 7.5 4.2 16.5', 'M12 6.5 10 4.5', 'M12 6.5l2-2', 'M12 17.5l-2 2', 'M12 17.5l2 2'],
        bell: ['M6 9a6 6 0 0 1 12 0v5l2 3H4l2-3V9Z', 'M10 21h4M12 2v1'],
        equipment: ['M5 4h14v16H5Z', 'M9 8h6M9 12h6M9 16h2'],
        tune: ['M4 6h9', 'M17 6h3', 'M15 4v4', 'M4 12h3', 'M11 12h9', 'M9 10v4', 'M4 18h11', 'M19 18h1', 'M17 16v4'],
        reset: ['M4 10a8 8 0 1 0 3-5', 'M4 3v7h7'],
        close: ['M6 6l12 12', 'M18 6 6 18'],
        check: ['m5 12 4 4L19 6'],
        info: ['M12 3a9 9 0 1 0 0 18 9 9 0 0 0 0-18Z', 'M12 11v6M12 7h.01'],
        chevron: ['m6 9 6 6 6-6']
      };
      const svg = document.createElementNS('http://www.w3.org/2000/svg', 'svg');
      svg.setAttribute('viewBox', '0 0 24 24');
      svg.setAttribute('fill', 'none');
      svg.setAttribute('stroke', 'currentColor');
      svg.setAttribute('stroke-width', '1.8');
      svg.setAttribute('stroke-linecap', 'round');
      svg.setAttribute('stroke-linejoin', 'round');
      svg.setAttribute('aria-hidden', 'true');
      (paths[kind] || paths.equipment).forEach((data) => {
        const path = document.createElementNS('http://www.w3.org/2000/svg', 'path');
        path.setAttribute('d', data);
        svg.appendChild(path);
      });
      return svg;
    }

    function runtimeEquipmentAppearance(domainSlot) {
      // PoolIds domain actuator identities; labels and device indices can change.
      const appearances = {
        14: { icon: 'waves', tone: 'blue' },
        15: { icon: 'drop', tone: 'cyan' },
        16: { icon: 'flask', tone: 'green' },
        17: { icon: 'robot', tone: 'purple' },
        18: { icon: 'fill', tone: 'green' },
        19: { icon: 'bolt', tone: 'amber' },
        20: { icon: 'thermometer', tone: 'red' },
        22: { icon: 'light', tone: 'orange' }
      };
      return appearances[domainSlot] || { icon: 'equipment', tone: 'neutral' };
    }

    function setRuntimeActionText(element, value) {
      if (element.textContent !== value) element.textContent = value;
    }

    function setRuntimeActionAttribute(element, name, value) {
      if (element.getAttribute(name) !== value) element.setAttribute(name, value);
    }

    function setRuntimeActionDisabled(element, value) {
      if (element.disabled !== value) element.disabled = value;
    }

    // Running state of a target, matching the switch column: the actual state
    // when known, otherwise the desired state. null means the state is unknown.
    function runtimeTargetRunning(target) {
      const actual = target && target.actualOn;
      if (typeof actual === 'boolean') return actual;
      const desired = target && target.desiredOn;
      return typeof desired === 'boolean' ? desired : null;
    }

    function buildDashboardManagementButton(onOpen, label) {
      const button = document.createElement('button');
      button.type = 'button';
      button.className = 'dashboard-tile-open';
      button.setAttribute('aria-label', label);
      button.setAttribute('aria-haspopup', 'dialog');
      button.addEventListener('click', (event) => {
        event.stopPropagation();
        onOpen(button);
      });
      return button;
    }

    function buildFlowSwitch(options) {
      const settings = options && typeof options === 'object' ? options : {};
      const host = settings.host || document.createElement('label');
      const interactive = settings.interactive !== false;
      host.classList.add('flow-switch-control');
      if (!settings.host) host.classList.add('flow-switch-inline');

      let input = null;
      if (interactive) {
        input = document.createElement('input');
        input.type = 'checkbox';
        input.className = 'flow-switch-input';
        input.setAttribute('role', 'switch');
      }
      const visual = document.createElement('span');
      visual.className = 'flow-switch-visual';
      visual.setAttribute('aria-hidden', 'true');
      const track = document.createElement('span');
      track.className = 'flow-switch-track';
      const thumb = document.createElement('span');
      thumb.className = 'flow-switch-thumb';
      track.appendChild(thumb);
      visual.appendChild(track);
      if (input) host.append(input, visual);
      else host.appendChild(visual);

      const state = {
        checked: false,
        disabled: false,
        locked: false,
        pending: false,
        label: '',
        title: ''
      };
      const view = {
        element: host,
        input,
        visual,
        update(nextState) {
          const next = nextState && typeof nextState === 'object' ? nextState : {};
          Object.keys(state).forEach((key) => {
            if (Object.prototype.hasOwnProperty.call(next, key)) state[key] = next[key];
          });
          const checked = state.checked === true;
          const disabled = state.disabled === true;
          const locked = state.locked === true;
          const pending = state.pending === true;
          visual.classList.toggle('is-checked', !input && checked);
          host.classList.toggle('is-disabled', disabled);
          host.classList.toggle('is-locked', locked && !disabled);
          host.classList.toggle('is-pending', pending);
          if (!input) return;
          if (input.checked !== checked) input.checked = checked;
          setRuntimeActionDisabled(input, disabled || locked);
          setRuntimeActionAttribute(input, 'aria-busy', pending ? 'true' : 'false');
          if (state.label) setRuntimeActionAttribute(input, 'aria-label', String(state.label));
          else input.removeAttribute('aria-label');
          if (state.title) setRuntimeActionAttribute(input, 'title', String(state.title));
          else input.removeAttribute('title');
        }
      };
      if (input) {
        input.addEventListener('change', (event) => {
          state.checked = input.checked;
          if (typeof settings.onChange === 'function') settings.onChange(input.checked, event);
        });
      }
      view.update(settings);
      return view;
    }

    function buildRuntimeActionCell(target, column, buildSwitch, buildSetpoint) {
      const cell = document.createElement('td');
      let update;
      if (column.muted) cell.className = 'runtime-counter-secondary';
      if (column.type === 'switch') {
        cell.className = 'runtime-action-switch-cell';
        const control = buildSwitch(target, column);
        cell.appendChild(control.element);
        update = control.update;
      } else if (column.type === 'setpoint') {
        const control = buildSetpoint(target, column);
        cell.appendChild(control.element); update = control.update;
      } else if (column.type === 'datetime') {
        const empty = document.createElement('span');
        empty.textContent = '—';
        const day = document.createElement('div');
        day.className = 'runtime-counter-volume';
        const time = document.createElement('div');
        time.className = 'runtime-counter-duration';
        cell.append(empty, day, time);
        update = (current) => {
          const value = runtimeCounterValue(current, column.key);
          const date = typeof value === 'number' && value > 0 ? new Date(value * 1000) : null;
          const valid = !!date && Number.isFinite(date.getTime());
          if (empty.hidden !== valid) empty.hidden = valid;
          if (day.hidden !== !valid) day.hidden = !valid;
          if (time.hidden !== !valid) time.hidden = !valid;
          if (!valid) return;
          const locale = document.documentElement.lang || 'fr';
          setRuntimeActionText(day, date.toLocaleDateString(locale, { day: '2-digit', month: 'short', year: 'numeric' }));
          setRuntimeActionText(time, date.toLocaleTimeString(locale, { hour: '2-digit', minute: '2-digit', second: '2-digit', hour12: false }));
        };
      } else if (column.type === 'enum') {
        const badge = document.createElement('span');
        cell.appendChild(badge);
        update = (current) => {
          const value = runtimeCounterValue(current, column.key);
          const state = column.states.find((item) => item.value === value);
          setRuntimeActionAttribute(badge, 'class', 'runtime-action-state runtime-action-state-' + (state ? state.tone : 'neutral'));
          setRuntimeActionText(badge, state ? state.label : '—');
        };
      } else {
        const duration = document.createElement('div');
        duration.className = 'runtime-counter-duration';
        const volume = document.createElement('div');
        volume.className = 'runtime-counter-volume';
        cell.append(duration, volume);
        update = (current) => {
          const durationValue = runtimeCounterValue(current, column.durationKey);
          const volumeValue = runtimeCounterValue(current, column.volumeKey);
          const empty = !durationValue && !volumeValue;
          if (cell.classList.contains('is-empty') !== empty) cell.classList.toggle('is-empty', empty);
          setRuntimeActionText(duration, formatRuntimeCounterDuration(durationValue));
          setRuntimeActionText(volume, formatRuntimeCounterVolume(volumeValue));
        };
      }
      update(target);
      return { element: cell, update };
    }

    async function openRuntimeActionDialog(entry, config, trigger) {
      if (runtimeActionDialog || runtimeActionBusyKey) return;
      const actions = Array.isArray(entry.actions) ? entry.actions : [];
      const inputAction = actions.find((action) => action.id === config.inputAction);
      const allAction = actions.find((action) => action.id === config.allAction);
      if (!inputAction || !allAction) return;

      const dialog = document.createElement('dialog');
      dialog.className = 'runtime-action-dialog';
      const equipmentLayout = config.layout === 'equipment-management';
      const alarmLayout = config.layout === 'alarm-management';
      const managementLayout = equipmentLayout || alarmLayout;
      dialog.classList.toggle('runtime-management-dialog', managementLayout);
      dialog.classList.toggle('runtime-alarm-dialog', alarmLayout);
      dialog.classList.toggle('runtime-equipment-dialog', equipmentLayout);
      const columns = equipmentLayout ? config.columns.filter(column => column.type !== 'setpoint') : config.columns;
      dialog.classList.toggle('is-safe-action', config.destructive === false);
      const actionClass = config.destructive === false ? 'btn-tonal' : 'btn-tonal danger-action';
      dialog.setAttribute('aria-labelledby', 'runtimeActionDialogTitle');
      dialog.setAttribute('aria-describedby', 'runtimeActionDialogDescription');
      const title = document.createElement('h2');
      title.id = 'runtimeActionDialogTitle';
      title.textContent = config.title;
      const count = document.createElement('div');
      count.className = 'runtime-counter-count';
      const details = document.createElement('details');
      details.className = 'runtime-counter-details';
      const summary = document.createElement('summary');
      summary.textContent = config.detailsLabel;
      const description = document.createElement('p');
      description.id = 'runtimeActionDialogDescription';
      description.textContent = config.description;
      details.append(summary, description);
      const tableContainer = document.createElement('div');
      tableContainer.className = 'runtime-counter-table-scroll';
      tableContainer.tabIndex = 0;
      tableContainer.setAttribute('role', 'region');
      tableContainer.setAttribute('aria-label', config.metricsLabel);
      const feedback = document.createElement('p');
      feedback.className = 'runtime-action-dialog-feedback';
      feedback.setAttribute('role', 'status');
      const buttons = document.createElement('div');
      buttons.className = 'btn-row';
      const close = document.createElement('button');
      close.type = 'button';
      close.className = 'secondary';
      close.textContent = tr('dashboard.action.close', 'Fermer');
      close.addEventListener('click', () => dialog.close());
      const resetAll = document.createElement('button');
      resetAll.type = 'button';
      resetAll.className = actionClass;
      resetAll.textContent = config.allButtonText;
      resetAll.disabled = true;
      const legend = document.createElement('div');
      legend.className = 'runtime-counter-legend';
      legend.textContent = config.metricsLabel;
      if (managementLayout) {
        const header = document.createElement('div');
        header.className = 'runtime-management-header';
        const heading = document.createElement('div');
        heading.className = 'runtime-management-heading';
        if (equipmentLayout) {
          const subtitle = document.createElement('p');
          subtitle.className = 'runtime-equipment-subtitle';
          subtitle.textContent = tr('equipment.subtitle', 'Contrôle et suivi de consommation');
          heading.append(title, subtitle);
        } else heading.append(title);
        buttons.classList.add('runtime-management-actions');
        close.classList.add('runtime-management-close');
        close.replaceChildren(buildRuntimeActionIcon('close'));
        close.setAttribute('aria-label', tr('dashboard.action.close', 'Fermer'));
        resetAll.classList.add('runtime-management-all-action');
        resetAll.prepend(buildRuntimeActionIcon(equipmentLayout ? 'reset' : 'check'));
        buttons.append(resetAll, close);
        const status = document.createElement('div');
        status.className = 'runtime-management-status';
        status.append(count, buttons);
        header.append(heading, status);
        const panel = document.createElement('div');
        panel.className = 'runtime-management-panel';
        const footer = document.createElement('div');
        footer.className = 'runtime-management-footer';
        legend.prepend(buildRuntimeActionIcon('info'));
        summary.prepend(buildRuntimeActionIcon('chevron'));
        footer.append(legend, details);
        panel.append(tableContainer, feedback, footer);
        dialog.append(header, panel);
      } else {
        buttons.append(legend, close, resetAll);
        dialog.append(title, count, tableContainer, feedback, buttons, details);
      }
      document.body.appendChild(dialog);
      runtimeActionDialog = dialog;
      let pending = false;
      let loading = false;
      let backgroundLoading = false;
      let targets = [];
      let rowViews = [];
      let rowButtons = [];
      let switchControls = [];
      let selection = null;
      let confirmationRow = null;
      let confirmationButtons = [];
      let overridePanel = null;
      let tableRefreshPromise = null;
      let tableReadFailed = false;
      let commandCompletion = Promise.resolve();
      const eligible = (target) => !config.eligibleKey || runtimeCounterValue(target, config.eligibleKey) === true;
      const automatic = (target) => !!config.automaticKey && runtimeCounterValue(target, config.automaticKey) === true;
      runtimeActionDialogRefresh = {
        domain: normalizeRuntimeMeasureDomainKey(entry.domain),
        refresh: refreshLiveTable
      };

      function updateControls() {
        const blocked = pending || (loading && !backgroundLoading);
        setRuntimeActionDisabled(close, pending);
        setRuntimeActionDisabled(resetAll, blocked || !targets.some(eligible));
        rowButtons.forEach(({ button, target }) => { setRuntimeActionDisabled(button, blocked || !eligible(target)); });
        switchControls.forEach(({ input, available }) => { setRuntimeActionDisabled(input, blocked || !available); });
        confirmationButtons.forEach((button) => { setRuntimeActionDisabled(button, blocked); });
        if (overridePanel) overridePanel.update(blocked);
      }

      function clearConfirmation(restoreFocus = true) {
        if (confirmationRow) confirmationRow.remove();
        const previous = selection;
        if (previous && previous.row) previous.row.classList.remove('is-selected', 'is-override-selected');
        if (previous && previous.kind === 'override') previous.button.setAttribute('aria-expanded', 'false');
        overridePanel = null;
        confirmationRow = null;
        confirmationButtons = [];
        selection = null;
        if (restoreFocus && previous && previous.button.isConnected) previous.button.focus();
      }

      function selectTarget(target, action, value, button, row = null) {
        if (pending || (loading && !backgroundLoading) || runtimeActionBusyKey || !eligible(target)) return;
        const sameTarget = selection && selection.action === action && selection.value === value;
        clearConfirmation(false);
        if (sameTarget) {
          button.focus();
          return;
        }
        selection = { target, action, value, button, row };
        renderConfirmation();
      }

      function renderConfirmation(focus = true) {
        const { target, row } = selection;
        if (row) row.classList.add('is-selected');
        confirmationRow = document.createElement('tr');
        confirmationRow.className = 'runtime-counter-confirmation';
        const cell = document.createElement('td');
        cell.colSpan = columns.length + 2;
        const line = document.createElement('div');
        line.className = 'runtime-counter-confirmation-line';
        const copy = document.createElement('div');
        copy.className = 'runtime-counter-confirmation-copy';
        copy.id = 'runtimeCounterConfirmationText';
        copy.textContent = config.confirmationText.replace('{target}', target.label);
        const hint = document.createElement('small');
        hint.textContent = config.confirmationHint;
        copy.appendChild(hint);
        const controls = document.createElement('div');
        controls.className = 'runtime-counter-confirmation-controls';
        const cancel = document.createElement('button');
        cancel.type = 'button';
        cancel.className = 'secondary btn-compact';
        cancel.textContent = tr('dashboard.action.cancel', 'Annuler');
        cancel.addEventListener('click', () => clearConfirmation());
        const confirm = document.createElement('button');
        confirm.type = 'button';
        confirm.className = actionClass + ' btn-compact runtime-counter-confirm';
        confirm.textContent = config.confirmButtonText;
        confirm.setAttribute('aria-describedby', copy.id);
        confirm.addEventListener('click', () => {
          if (selection) resetTarget(selection.target, selection.action, selection.value);
        });
        confirmationButtons = [cancel, confirm];
        controls.append(cancel, confirm);
        line.append(copy, controls);
        cell.appendChild(line);
        confirmationRow.appendChild(cell);
        if (row) row.after(confirmationRow);
        else tableContainer.querySelector('tbody').appendChild(confirmationRow);
        if (focus) confirm.focus();
      }

      function captureTableInteraction() {
        const active = document.activeElement;
        return {
          selection,
          active,
          focusedSwitch: switchControls.find(({ input }) => input === active),
          focusedRow: rowButtons.find(({ button }) => button === active),
          focusedConfirmation: confirmationButtons.indexOf(active),
          scrollLeft: tableContainer.scrollLeft,
          scrollTop: tableContainer.scrollTop
        };
      }

      function renderTable(updatedSlots = [], interaction = null) {
        // Keep cells and listeners mounted while the row structure is stable.
        const sameRows = targets.length > 0 && targets.length === rowViews.length && targets.every((target, index) => {
          const previous = rowViews[index].target;
          return target.value === previous.value && target.kind === previous.kind && ('actualOn' in target) === ('actualOn' in previous) &&
            !!target.deviceId === !!previous.deviceId &&
            automatic(target) === automatic(previous) &&
            target.override_supported === previous.override_supported;
        });
        if (sameRows) {
          targets = targets.map((current, index) => {
            const view = rowViews[index];
            // Existing event handlers share this row's current data object.
            Object.keys(view.target).forEach((key) => { if (!(key in current)) delete view.target[key]; });
            Object.assign(view.target, current);
            updateRow(view);
            if (updatedSlots.includes(current.value)) view.row.classList.add('is-updated');
            return view.target;
          });
          if (!interaction) clearConfirmation(false);
          else if (selection?.kind === 'override' && overridePanel?.changed()) clearConfirmation();
          else if (selection && selection.row && !eligible(selection.target)) clearConfirmation();
          else if (selection && !selection.row && config.eligibleKey) {
            selection.target[config.eligibleKey] = targets.some(eligible);
            if (!eligible(selection.target)) clearConfirmation();
          }
          updateCount();
          return;
        }
        const previousSelection = interaction && interaction.selection;
        clearConfirmation(false);
        tableContainer.replaceChildren();
        rowButtons = [];
        switchControls = [];
        rowViews = [];
        updateCount();
        if (!targets.length) return;
        const table = document.createElement('table');
        table.className = 'runtime-counter-table';
        table.classList.toggle('has-text-actions', config.rowPresentation === 'text');
        table.classList.toggle('has-switches', columns.some((column) => column.type === 'switch'));
        const caption = document.createElement('caption');
        caption.className = 'visually-hidden';
        caption.textContent = config.metricsLabel;
        const head = document.createElement('thead');
        const headerRow = document.createElement('tr');
        [config.inputLabel, ...columns.map((column) => equipmentLayout && column.type === 'switch' ? tr('equipment.state', 'État') : column.label),
          (equipmentLayout ? tr('equipment.actions', 'Actions') : tr('dashboard.action.column', 'Action'))].forEach((text) => {
          const th = document.createElement('th');
          th.scope = 'col';
          th.textContent = text;
          headerRow.appendChild(th);
        });
        head.appendChild(headerRow);
        if (!equipmentLayout && config.rowPresentation !== 'text') {
          const actionHeading = document.createElement('span');
          actionHeading.className = 'visually-hidden';
          actionHeading.textContent = headerRow.lastElementChild.textContent;
          headerRow.lastElementChild.replaceChildren(actionHeading);
        }
        const body = document.createElement('tbody');
        targets.forEach((target) => {
          const row = document.createElement('tr');
          row.className = 'runtime-counter-device';
          row.addEventListener('animationend', (event) => {
            if (event.target === row) row.classList.remove('is-updated');
          });
          if (updatedSlots.includes(target.value)) row.classList.add('is-updated');
          const name = document.createElement('th');
          name.scope = 'row';
          const indicator = managementLayout ? null : document.createElement('span');
          if (indicator) {
            indicator.className = 'runtime-counter-state';
            indicator.setAttribute('role', 'img');
          }
          const label = document.createElement('span');
          const identity = document.createElement('div');
          identity.className = 'runtime-management-identity';
          let iconHost = null;
          if (managementLayout) {
            const content = document.createElement('div');
            content.className = 'runtime-management-name';
            iconHost = document.createElement('span');
            identity.appendChild(label);
            content.append(iconHost, identity);
            name.appendChild(content);
          } else {
            if ('actualOn' in target) name.appendChild(indicator);
            name.appendChild(label);
          }
          let deviceId = null;
          if (target.deviceId) {
            deviceId = document.createElement('span');
            deviceId.className = 'runtime-counter-device-id';
            (managementLayout ? identity : name).appendChild(deviceId);
          }
          row.appendChild(name);
          const cells = columns.map((column) => buildRuntimeActionCell(target, column, buildSwitch, buildSetpoint));
          cells.forEach((cell) => row.appendChild(cell.element));
          const view = { target, row, name, indicator, label, deviceId, cells, iconHost,
            iconKind: null, reset: null, override: null };
          rowViews.push(view);
          const actionCell = document.createElement('td');
          const rowActions = document.createElement('div');
          rowActions.className = 'runtime-equipment-row-actions';
          const actionHost = equipmentLayout ? rowActions : actionCell;
          if (equipmentLayout) {
            actionCell.appendChild(rowActions);
            if (target.override_supported && config.overrideActions) {
              view.override = buildOverrideControls(target);
              rowActions.appendChild(view.override.element);
            }
          }
          if (automatic(target)) {
            const automaticLabel = document.createElement('span');
            automaticLabel.className = 'runtime-counter-volume';
            automaticLabel.textContent = config.automaticText;
            actionCell.appendChild(automaticLabel);
            row.appendChild(actionCell);
            updateRow(view);
            body.appendChild(row);
            return;
          }
          const reset = document.createElement('button');
          reset.type = 'button';
          if (config.rowPresentation === 'text') {
            reset.className = actionClass + ' btn-compact';
            reset.textContent = config.rowButtonText;
          } else {
            reset.className = 'runtime-counter-reset';
            if (equipmentLayout) reset.appendChild(buildRuntimeActionIcon('reset'));
            else {
              const glyph = document.createElement('span');
              glyph.textContent = '↺';
              glyph.setAttribute('aria-hidden', 'true');
              reset.appendChild(glyph);
            }
          }
          view.reset = reset;
          reset.addEventListener('click', () => selectTarget(target, inputAction, target.value, reset, row));
          actionHost.appendChild(reset);
          row.appendChild(actionCell);
          rowButtons.push({ button: reset, target: target });
          updateRow(view);
          body.appendChild(row);
        });
        table.append(caption, head, body);
        tableContainer.appendChild(table);
        if (previousSelection && previousSelection.kind !== 'override') {
          const previous = previousSelection;
          const selectedRow = previous.row && rowButtons.find(({ target }) => target.value === previous.value);
          const target = selectedRow ? selectedRow.target : previous.row ? null : {
            label: config.allLabel,
            ...(config.eligibleKey ? { [config.eligibleKey]: targets.some(eligible) } : {})
          };
          if (target && eligible(target)) {
            selection = { target, action: previous.action, value: previous.value,
              button: selectedRow ? selectedRow.button : resetAll,
              row: selectedRow ? selectedRow.button.closest('tr') : null };
            renderConfirmation(false);
          }
        }
        if (interaction) {
          const { active, focusedSwitch, focusedRow, focusedConfirmation, scrollLeft, scrollTop } = interaction;
          const control = focusedSwitch
            ? switchControls.find(({ target, column }) =>
              target.value === focusedSwitch.target.value && column === focusedSwitch.column)?.input
            : focusedRow
              ? rowButtons.find(({ target }) => target.value === focusedRow.target.value)?.button
              : focusedConfirmation >= 0 ? confirmationButtons[focusedConfirmation] : null;
          if (document.activeElement === active || document.activeElement === document.body) {
            if (control) control.focus({ preventScroll: true });
            else if (active && !active.isConnected) close.focus({ preventScroll: true });
          }
          tableContainer.scrollLeft = scrollLeft;
          tableContainer.scrollTop = scrollTop;
        }
      }

      function updateCount() {
        setRuntimeActionText(count, equipmentLayout
          ? tr('equipment.activeCount', '{active} actif(s) / {count}').replace('{active}', String(targets.filter(target => target.actualOn === true).length)).replace('{count}', String(targets.length))
          : config.countText.replace('{count}', String(targets.length)).replace('{eligible}', String(targets.filter(eligible).length)));
      }

      function updateRow(view) {
        const { target, name, indicator, label, deviceId, cells, iconHost, reset } = view;
        if (iconHost) {
          const appearance = equipmentLayout ? runtimeEquipmentAppearance(target.domainSlot) : {
            icon: 'bell', tone: target.condition === 1 ? 'red'
              : target.condition === 2 || target.latchState === 1 ? 'amber' : 'neutral'
          };
          setRuntimeActionAttribute(iconHost, 'class', 'runtime-management-icon tone-' + appearance.tone);
          if (view.iconKind !== appearance.icon) {
            iconHost.replaceChildren(buildRuntimeActionIcon(appearance.icon));
            view.iconKind = appearance.icon;
          }
        }
        setRuntimeActionAttribute(name, 'aria-label', target.label);
        if (indicator) {
          const actualKnown = typeof target.actualOn === 'boolean';
          const running = actualKnown && target.actualOn;
          if (indicator.classList.contains('is-running') !== running) indicator.classList.toggle('is-running', running);
          setRuntimeActionAttribute(indicator, 'aria-label', actualKnown
            ? (target.actualOn ? tr('dashboard.action.running', 'En marche') : tr('dashboard.action.stopped', 'À l’arrêt'))
            : tr('dashboard.action.unknownState', 'État indisponible'));
        }
        setRuntimeActionText(label, target.name || target.label);
        if (deviceId) setRuntimeActionText(deviceId, target.deviceId);
        if (reset) {
          setRuntimeActionAttribute(reset, 'title', config.rowButtonText + ' — ' + target.label);
          setRuntimeActionAttribute(reset, 'aria-label', config.rowButtonText + ' — ' + target.label);
        }
        cells.forEach((cell) => cell.update(target));
        if (view.override) view.override.update(target);
      }

      function buildSetpoint(target, column) {
        const wrapper = document.createElement('div');
        if (!target.kind || target.kind === 4) {
          wrapper.textContent = '—';
          return { element: wrapper, update: () => {}, setPending: () => {} };
        }
        wrapper.className = 'runtime-setpoint';
        const discrete = target.kind === 1;
        const field = document.createElement('div');
        field.className = 'runtime-setpoint-field';
        const border = document.createElement('span');
        border.className = 'runtime-setpoint-border';
        border.setAttribute('aria-hidden', 'true');
        const legend = document.createElement('span');
        legend.className = 'runtime-setpoint-legend';
        setRuntimeActionText(legend, column.label);
        const inner = document.createElement('span');
        inner.className = 'runtime-setpoint-inner';
        const prefix = document.createElement('span');
        prefix.className = 'runtime-setpoint-prefix';
        const prefixValue = document.createElement('span');
        const arrow = document.createElement('span');
        arrow.className = 'runtime-setpoint-arrow';
        setRuntimeActionText(arrow, '→');
        prefix.append(prefixValue, arrow);
        prefix.hidden = true;
        const input = document.createElement(discrete ? 'select' : 'input');
        input.className = 'runtime-setpoint-input';
        if (!discrete) { input.type = 'number'; input.step = 'any'; }
        input.required = true;
        input.setAttribute('aria-label', column.label + ' — ' + target.label);
        const unit = document.createElement('span');
        unit.className = 'runtime-setpoint-unit';
        const applyBtn = document.createElement('button');
        applyBtn.type = 'button';
        applyBtn.className = 'runtime-setpoint-apply';
        applyBtn.setAttribute('aria-label', tr('dashboard.action.applySetpoint', 'Appliquer la consigne'));
        applyBtn.appendChild(buildRuntimeActionIcon('check'));
        applyBtn.hidden = true;
        inner.append(prefix, input, unit, applyBtn);
        field.append(border, legend, inner);
        wrapper.appendChild(field);
        const status = document.createElement('small');
        status.id = 'runtime-setpoint-status-' + entry.id + '-' + target.value + '-' + column.action;
        status.setAttribute('aria-live', 'polite');
        status.setAttribute('aria-atomic', 'true');
        input.setAttribute('aria-describedby', status.id);
        wrapper.appendChild(status);
        const control = { input, target, column, available: false };
        const applyControl = { input: applyBtn, target, column, available: false };
        switchControls.push(control, applyControl);
        // A local submission survives HTTP completion until the runtime snapshot
        // contains it. The server then owns its acceptance/convergence status.
        let submission = null;
        let editing = false;
        let commandPending = false;
        let lastCurrent = target;
        let validationRequested = false;
        // Keep controls mounted and preserve drafts when capabilities change.
        function updateOptions(select, options) {
          const unchanged = select.options.length === options.length && options.every((option, index) =>
            select.options[index].value === String(option.value) && select.options[index].textContent === option.label);
          if (unchanged) return;
          const previousValue = select.value;
          select.replaceChildren(...options.map(({ value, label }) => {
            const option = document.createElement('option');
            option.value = String(value);
            option.textContent = label;
            return option;
          }));
          select.value = previousValue;
        }
        function renderStatus(current) {
          const suffix = ([' %', ' %', ' °C', ' rpm'][current.unit] || '').trim();
          const observed = current.observedSetpoint == null ? null : current.observedSetpoint;
          setRuntimeActionText(unit, suffix);
          const phase = Number(current.phase) || 0;
          if (submission?.state === 'accepted' && current.setpoint === submission.value) submission = null;
          const transmitting = submission?.state === 'sending' || commandPending;
          const awaitingSnapshot = submission?.state === 'accepted';
          const rejected = submission?.state === 'rejected';
          const awaitingApplication = phase === 5 && !submission;
          const waiting = transmitting || awaitingSnapshot || phase === 1 || phase === 5 || phase === 7;
          const failed = rejected || phase === 3 || phase === 6;
          const confirmed = phase === 2 && Number(current.quality) === 2;
          const display = submission ? submission.value
            : (waiting || failed || phase === 4) ? current.setpoint
            : (observed ?? current.setpoint);
          if (!editing) input.value = String(display ?? '');
          const off = runtimeTargetRunning(current) === false;
          control.available = current.controllable === true && !off;
          applyControl.available = control.available;
          let state = 'neutral';
          if (transmitting) state = 'pending';
          else if (off) state = 'disabled';
          else if (editing) state = 'editing';
          else if (failed) state = 'error';
          else if (waiting) state = 'pending';
          else if (confirmed) state = 'confirmed';
          setRuntimeActionAttribute(field, 'class', 'runtime-setpoint-field is-' + state);
          // Show the last reading (left value) only during a transition, when it
          // differs from the value currently displayed in the field.
          const showPrefix = !discrete && observed != null && (waiting || failed || editing)
            && (input.value === '' || observed !== input.valueAsNumber);
          prefix.hidden = !showPrefix;
          if (showPrefix) setRuntimeActionText(prefixValue, String(observed));
          // An acknowledged device may accept a replacement while still settling.
          applyBtn.hidden = !((editing || rejected) && !transmitting && !off);
          const blocked = pending || (loading && !backgroundLoading);
          setRuntimeActionDisabled(input, blocked || !control.available);
          setRuntimeActionDisabled(applyBtn, blocked || !control.available);
          const invalid = validationRequested && !input.validity.valid;
          setRuntimeActionAttribute(input, 'aria-invalid', String(invalid));
          let statusText;
          let visible = false;
          if (invalid) {
            statusText = input.validationMessage;
            visible = true;
          } else if (transmitting) {
            statusText = tr('dashboard.action.confirming', 'Confirmation en cours…');
          } else if (editing) {
            statusText = tr('dashboard.action.setpointDraft', 'Modification non appliquée');
            visible = true;
          } else if (failed) {
            statusText = phase === 6 && !rejected
              ? tr('dashboard.action.deliveryExpired', 'Délai de commande dépassé · Nouvelle demande nécessaire')
              : rejected ? submission.error : tr('dashboard.action.failed', 'Échec de la commande');
            visible = true;
          } else if (current.communicationDegraded) {
            statusText = current.desiredOn === false
              ? tr('dashboard.action.stopUnconfirmed', 'Arrêt demandé · confirmation en attente')
              : phase === 7
                ? tr('dashboard.action.verifyingWrite', 'Communication dégradée · Vérification de la commande')
                : tr('dashboard.action.linkDegraded', 'Communication dégradée');
            if (current.observationAgeMs != null)
              statusText += ' · ' + tr('dashboard.action.readAge', 'Dernière mesure il y a {s} s')
                .replace('{s}', Math.floor(current.observationAgeMs / 1000));
            visible = true;
          } else if (awaitingApplication) {
            const runningConfirmed = current.actualOn === true && current.desiredOn === true
              && Number(current.quality) === 2;
            statusText = runningConfirmed
              ? tr('dashboard.action.runningAwaitingSetpoint', 'Marche confirmée · Consigne en attente')
              : tr('dashboard.action.awaitingApplication', 'Commande acceptée · Application en attente');
            visible = true;
          } else if (waiting) {
            statusText = tr('dashboard.action.confirming', 'Confirmation en cours…');
          } else if (phase === 4) {
            statusText = tr('dashboard.action.setpointFrozen', 'Application suspendue');
            visible = true;
          } else if (off) {
            statusText = tr('dashboard.action.setpointOff', 'Consigne désactivée à l’arrêt');
          } else if (confirmed && current.acceptedSetpoint != null && current.setpoint !== current.acceptedSetpoint) {
            statusText = tr('dashboard.action.setpointAdjusted', 'Demandé : {requested} · Retenu : {accepted}')
              .replace('{requested}', String(current.setpoint) + ' ' + suffix)
              .replace('{accepted}', String(current.acceptedSetpoint) + ' ' + suffix);
            visible = true;
          } else {
            const qualityKeys = ['unknownState', 'estimated', 'confirmed', 'stale'];
            const qualityFallbacks = ['État indisponible', 'Valeur estimée', 'Confirmé', 'Dernière lecture périmée'];
            const quality = Number(current.quality) || 0;
            statusText = tr('dashboard.action.' + (qualityKeys[quality] || qualityKeys[0]),
              qualityFallbacks[quality] || qualityFallbacks[0]);
            visible = quality !== 2;
          }
          setRuntimeActionAttribute(status, 'class', 'runtime-setpoint-status' + (visible ? '' : ' visually-hidden'));
          setRuntimeActionText(status, statusText);
        }
        async function applySetpoint() {
          if (!control.available || pending || runtimeActionBusyKey) return;
          validationRequested = true;
          renderStatus(lastCurrent);
          if (!input.reportValidity()) return;
          const value = discrete ? Number(input.value) : input.valueAsNumber;
          if (!Number.isFinite(value)) return;
          const action = actions.find((item) => item.id === column.action);
          if (!action) return;
          submission = { value, state: 'sending', error: '' };
          editing = false;
          validationRequested = false;
          renderStatus(lastCurrent);
          try {
            const result = await applyTargetAction(target, action, value, target.value,
              tr('dashboard.action.setpointAccepted', 'Consigne acceptée'));
            submission.state = result.ok ? 'accepted' : 'rejected';
            submission.error = result.error;
          } catch (error) {
            submission.state = 'rejected';
            submission.error = error.message || tr('dashboard.action.error', 'Commande refusée');
          } finally {
            renderStatus(lastCurrent);
          }
        }
        input.addEventListener('input', () => {
          editing = true;
          if (submission?.state === 'rejected') submission = null;
          renderStatus(lastCurrent);
        });
        applyBtn.addEventListener('click', () => { applySetpoint(); });
        const mode = document.createElement('select');
        mode.className = 'control-input';
        mode.setAttribute('aria-label', tr('pool.driver.runMode', 'Mode de fonctionnement') + ' — ' + target.label);
        const modeControl = { input: mode, target, column, available: false };
        switchControls.push(modeControl);
        mode.addEventListener('change', () => {
          if (!modeControl.available || pending || runtimeActionBusyKey) return;
          const action = actions.find(item => item.id === 'mode');
          if (action) applyTargetAction(target, action, Number(mode.value), target.value,
            tr('pool.driver.modeAccepted', 'Mode accepté'));
        });
        wrapper.appendChild(mode);
        const telemetryRows = [];
        if (target.telemetry) {
          const details = document.createElement('details');
          const summary = document.createElement('summary'); summary.textContent = tr('pool.telemetry.title', 'Mesures détaillées');
          details.appendChild(summary);
          Object.keys(target.telemetry).forEach(key => {
            const row = document.createElement('div');
            const name = document.createElement('span');
            name.textContent = tr('pool.telemetry.' + key, key.replaceAll('_', ' ')) + ' : ';
            const value = document.createElement('span'); row.append(name, value); details.appendChild(row);
            telemetryRows.push({ key, value });
          });
          wrapper.appendChild(details);
        }
        return { element: wrapper, update: (current) => {
          lastCurrent = current;
          control.available = current.controllable === true && runtimeTargetRunning(current) !== false;
          if (discrete) {
            updateOptions(input, (current.steps || []).map(value => ({ value, label: String(value) })));
          } else {
            setRuntimeActionAttribute(input, 'min', String(current.minimum));
            setRuntimeActionAttribute(input, 'max', String(current.maximum));
          }
          const modes = current.modes || [];
          updateOptions(mode, modes.map((label, value) => ({ value, label })));
          mode.hidden = !modes.length;
          modeControl.available = control.available && modes.length > 0;
          if (document.activeElement !== mode) mode.value = String(current.mode ?? 0);
          telemetryRows.forEach(({ key, value }) => {
            const reading = current.telemetry && current.telemetry[key];
            const text = reading == null ? '—' : typeof reading === 'boolean' ?
              (reading ? tr('pool.telemetry.yes', 'Oui') : tr('pool.telemetry.no', 'Non')) :
              (key === 'current' && typeof reading === 'number' && Number.isFinite(reading)
                ? reading.toFixed(2) : String(reading)) +
              (current.telemetry_units?.[key] ? ' ' + current.telemetry_units[key] : '');
            setRuntimeActionText(value, text);
          });
          renderStatus(current);
        }, setPending: (active) => { commandPending = active; renderStatus(lastCurrent); } };
      }

      function buildOverrideControls(target) {
        const wrapper = document.createElement('div');
        wrapper.className = 'runtime-override-control';
        const status = document.createElement('span');
        status.className = 'runtime-override-status';
        const button = document.createElement('button');
        button.type = 'button';
        button.className = 'secondary btn-compact runtime-override-open';
        button.setAttribute('aria-expanded', 'false');
        button.setAttribute('aria-controls', 'runtimeOverridePanel');
        const buttonLabel = document.createElement('span');
        button.append(buildRuntimeActionIcon('bolt'), buttonLabel);
        const control = { input: button, available: true, target, column: config.overrideActions };
        switchControls.push(control);
        button.addEventListener('click', async () => {
          if (pending || (loading && !backgroundLoading) || runtimeActionBusyKey) return;
          const alreadyOpen = selection && selection.kind === 'override' && selection.target.value === target.value;
          clearConfirmation(false);
          if (alreadyOpen) { button.focus(); return; }
          // A physical OFF notification may precede the override notification.
          // Re-read the lease on every opening, including after another UI acted.
          if (tableRefreshPromise) await tableRefreshPromise;
          if (!button.isConnected || pending || selection || !await refreshTable([], true)) return;
          if (!button.isConnected || pending || selection || button.disabled) return;
          selection = { kind: 'override', target, button, row: button.closest('tr') };
          renderOverridePanel();
          updateControls();
        });
        wrapper.append(status, button);
        return { element: wrapper, update: (current) => {
          const active = current.control_mode !== 'guided';
          const label = actuatorControlLabel(current, false);
          setRuntimeActionText(status, label);
          status.hidden = !label;
          status.classList.toggle('is-forced', active);
          wrapper.hidden = !current.override_supported && !active;
          const text = active ? tr('override.auto', 'Retour en automatique') :
            current.actualOn === true ? tr('override.stopTemp', 'Arrêt temporaire') :
            current.actualOn === false ? tr('override.startTemp', 'Démarrage temporaire') : tr('override.unknown', 'État inconnu');
          setRuntimeActionText(buttonLabel, text);
          setRuntimeActionAttribute(button, 'aria-label', text + ' — ' + current.label);
        } };
      }

      function renderOverridePanel() {
        const { target, button, row } = selection;
        button.setAttribute('aria-expanded', 'true');
        row.classList.add('is-override-selected');
        confirmationRow = document.createElement('tr');
        confirmationRow.className = 'runtime-counter-confirmation runtime-override-row';
        const cell = document.createElement('td');
        cell.colSpan = columns.length + 2;
        const panel = document.createElement('section');
        panel.id = 'runtimeOverridePanel';
        panel.className = 'runtime-override-panel';
        panel.setAttribute('aria-label', tr('override.panelTitle', 'Forçage temporaire') + ' — ' + (target.name || target.label));
        const controls = document.createElement('div');
        controls.className = 'runtime-override-controls';
        const fields = document.createElement('div');
        fields.className = 'runtime-override-fields';
        const makeField = (label) => {
          const field = document.createElement('fieldset');
          const legend = document.createElement('legend');
          legend.textContent = label;
          const choices = document.createElement('div');
          choices.className = 'runtime-override-choices';
          field.append(legend, choices);
          fields.appendChild(field);
          return { field, choices };
        };
        const active = target.control_mode !== 'guided';
        const observed = target.actualOn;
        const requested = observed === false;
        const verb = requested ? tr('override.startFor', 'Démarrer pendant') : tr('override.stopFor', 'Arrêter pendant');
        const durationField = makeField(verb);
        let minutes = 30;
        let custom = false;
        const durationButtons = [];
        const makeButton = (text) => {
          const node = document.createElement('button');
          node.type = 'button'; node.className = 'secondary btn-compact'; node.textContent = text;
          confirmationButtons.push(node);
          return node;
        };
        const customLabel = document.createElement('label');
        customLabel.className = 'runtime-override-custom';
        customLabel.textContent = tr('override.duration', 'Durée (minutes)');
        const duration = document.createElement('input');
        duration.type = 'number'; duration.required = true; duration.min = '1'; duration.max = '1440'; duration.step = '1'; duration.value = '30';
        duration.className = 'control-input';
        duration.setAttribute('aria-label', customLabel.textContent + ' — ' + target.label);
        customLabel.appendChild(duration);
        for (const value of [15, 30, 60, null]) {
          const time = value === null ? tr('override.other', 'Autre') : value === 60 ? '1 h' : value + ' min';
          const node = makeButton((requested ? 'ON · ' : 'OFF · ') + time);
          node.addEventListener('click', () => { custom = value === null; if (!custom) minutes = value; updateControls(); if (custom) duration.focus(); });
          durationButtons.push({ node, value }); durationField.choices.appendChild(node);
        }
        durationField.field.appendChild(customLabel);
        const hint = document.createElement('p');
        hint.className = 'runtime-override-hint';
        const footer = document.createElement('div');
        footer.className = 'runtime-override-footer';
        const release = makeButton(tr('override.auto', 'Retour en automatique'));
        release.classList.add('runtime-override-release');
        const cancel = makeButton(tr('dashboard.action.cancel', 'Annuler'));
        cancel.addEventListener('click', () => clearConfirmation());
        const apply = makeButton('');
        apply.className = 'primary btn-compact';
        panel.dataset.action = active ? 'release' : requested ? 'start' : 'stop';
        const run = (role, value) => {
          if (pending || runtimeActionBusyKey || (loading && !backgroundLoading)) return;
          const action = actions.find(item => item.id === config.overrideActions[role]);
          if (action) applyTargetAction(target, action, value, target.value, tr('override.accepted', 'Commande enregistrée'));
        };
        release.addEventListener('click', () => { if (!release.disabled) run('release', undefined); });
        apply.addEventListener('click', () => {
          if (apply.disabled || active || target.actualOn !== observed ||
              target.control_mode !== 'guided' || (custom && !duration.reportValidity())) return;
          run(requested ? 'on' : 'off', (custom ? Number(duration.value) : minutes) * 60);
        });
        duration.addEventListener('input', () => updateControls());
        fields.hidden = hint.hidden = apply.hidden = active;
        footer.append(cancel, apply);
        controls.append(fields, footer);
        const lease = document.createElement('strong');
        lease.className = 'runtime-override-lease';
        if (active) panel.append(lease, release);
        else panel.append(controls, hint);
        cell.appendChild(panel); confirmationRow.appendChild(cell); row.after(confirmationRow);
        overridePanel = { primary: active ? release : apply,
          changed: () => active !== (target.control_mode !== 'guided') ||
            (!active && target.actualOn !== observed),
          update: (blocked) => {
            if (active) {
              setRuntimeActionText(lease, actuatorControlLabel(target, false));
              setRuntimeActionDisabled(release, blocked);
              return;
            }
            const available = target.override_available === true && target.controllable === true;
            const refusal = available ? '' : poolRefusalMessage(target.override_refusal);
            setRuntimeActionText(hint, refusal
              ? tr('override.blocked', 'Indisponible : {reason}.').replace('{reason}', () => refusal)
              : tr('override.hint', 'Retour automatique au pilotage habituel à la fin du délai.'));
            hint.classList.toggle('is-error', refusal !== '');
            durationButtons.forEach(({ node, value }) => node.setAttribute('aria-pressed', String(custom ? value === null : value === minutes)));
            customLabel.hidden = !custom;
            duration.disabled = blocked || !available;
            durationButtons.forEach(({ node }) => setRuntimeActionDisabled(node, blocked || !available));
            release.hidden = !active;
            setRuntimeActionDisabled(release, blocked || release.hidden);
            setRuntimeActionDisabled(apply, active || typeof target.actualOn !== 'boolean' || blocked || !available);
            const amount = custom ? duration.value : minutes;
            setRuntimeActionText(apply, (requested ? tr('override.forceOn', 'Forcer marche') : tr('override.forceOff', 'Forcer arrêt')) + ' · ' + amount + ' min');
        } };
        (active ? release : durationButtons[0].node).focus();
      }

      function buildSwitch(target, column) {
        let state;
        const action = actions.find((item) => item.id === column.action);
        let available = false;
        const wrapper = document.createElement('div');
        wrapper.className = 'runtime-action-switch-control';
        const switchView = buildFlowSwitch({
          label: column.label + ' — ' + target.label,
          onChange: (requested) => {
            // Keep displaying the confirmed state while the firmware applies the command.
            switchView.update({ checked: state === true });
            if (!available || pending || (loading && !backgroundLoading) || runtimeActionBusyKey) return;
            clearConfirmation(false);
            // Switching the device also runs through the setpoint field: show it
            // as applying so the on/off command is reflected on the border.
            if (setpoint) setpoint.setPending(true);
            applyTargetAction(target, action, requested, runtimeCounterValue(target, column.targetKey),
              tr('dashboard.action.stateUpdated', 'État de {target} actualisé').replace('{target}', target.label))
              .finally(() => { if (setpoint) setpoint.setPending(false); });
          }
        });
        const input = switchView.input;
        const status = document.createElement('span');
        const control = { input, available, target, column };
        switchControls.push(control);
        const override = !equipmentLayout && target.override_supported && config.overrideActions ? buildOverrideControls(target) : null;
        if (equipmentLayout) status.className = 'visually-hidden';
        wrapper.append(switchView.element, status);
        const setpointColumn = equipmentLayout && config.columns.find(column => column.type === 'setpoint');
        const setpoint = setpointColumn && target.kind && target.kind !== 4 ? buildSetpoint(target, setpointColumn) : null;
        if (setpoint) wrapper.appendChild(setpoint.element);
        if (override) wrapper.appendChild(override.element);
        return { element: wrapper, update: (current) => {
          state = runtimeCounterValue(current, column.key);
          const actualUnknown = typeof state !== 'boolean';
          if (actualUnknown && typeof current.desiredOn === 'boolean') state = current.desiredOn;
          available = !!action && typeof state === 'boolean' && runtimeCounterValue(current, column.eligibleKey) === true;
          // Keep unlimited manual control for devices without active automation.
          const automaticOwner = current.control_automatic === true;
          const timed = !!override && (automaticOwner || current.control_mode !== 'guided');
          control.available = available && !automaticOwner && !timed;
          switchView.element.hidden = timed;
          if (override) override.update(current);
          if (setpoint) setpoint.update(current);
          switchView.update({
            checked: state === true,
            label: column.label + ' — ' + current.label,
            title: automaticOwner
              ? tr('dashboard.action.manualModeRequired', 'Choisir Manu pour une commande directe, ou utiliser Forcer… si disponible.')
              : available ? current.label : tr('dashboard.action.unavailable', 'Commande indisponible')
          });
          setRuntimeActionText(status, actualUnknown ? tr('dashboard.action.unknownState', 'État indisponible') : (state ? 'On' : 'Off'));
        } };
      }

      function refreshTable(updatedSlots = [], preserveInteraction = false) {
        if (tableRefreshPromise) return tableRefreshPromise;
        tableRefreshPromise = readTable(updatedSlots, preserveInteraction).finally(() => {
          tableRefreshPromise = null;
        });
        return tableRefreshPromise;
      }

      async function refreshLiveTable() {
        // A command owns its post-action read. Read again afterwards so a
        // later physical-state notification is not replaced by that snapshot.
        await commandCompletion;
        if (tableRefreshPromise) await tableRefreshPromise;
        if (!dialog.isConnected) return;
        const ok = await refreshTable([], true);
        if (!ok && dialog.isConnected) throw new Error(feedback.textContent);
      }

      async function readTable(updatedSlots, preserveInteraction) {
        const interaction = preserveInteraction ? captureTableInteraction() : null;
        loading = true;
        backgroundLoading = preserveInteraction;
        updateControls();
        try {
          const optionsUrl = config.optionsUrl === '/api/runtime/pooldevice_options'
            ? config.optionsUrl + '?enabled_only=1' : config.optionsUrl;
          const data = await fetchOkJson(optionsUrl, { cache: 'no-store' },
            config.errorText || tr('dashboard.action.targetsError', 'Liste des équipements indisponible'));
          if (!dialog.isConnected) return false;
          if (!Array.isArray(data.options) || data.options.some((option) =>
            !option || !Number.isInteger(option.value) || option.value < 0 ||
            option.value > 4294967295 || typeof option.label !== 'string')) {
            throw new Error(config.errorText || tr('dashboard.action.targetsError', 'Liste des équipements indisponible'));
          }
          targets = data.options;
          if (interaction) interaction.selection = selection;
          renderTable(updatedSlots, interaction);
          if (tableReadFailed) {
            feedback.textContent = '';
            feedback.classList.remove('is-error');
            tableReadFailed = false;
          }
          if (!targets.length) feedback.textContent = config.emptyText || tr('dashboard.action.noTargets', 'Aucun équipement enregistré');
          return true;
        } catch (err) {
          if (!dialog.isConnected) return false;
          // Do not keep stale numbers visible after a failed post-reset read.
          targets = [];
          tableReadFailed = true;
          renderTable();
          feedback.textContent = err && err.message ? err.message : String(err);
          feedback.classList.add('is-error');
          return false;
        } finally {
          loading = false;
          backgroundLoading = false;
          updateControls();
        }
      }

      async function resetTarget(target, action, value) {
        if (pending || (loading && !backgroundLoading) || runtimeActionBusyKey || !eligible(target)) return;
        if (!selection || selection.action !== action || selection.value !== value) return;
        await applyTargetAction(target, action, value, undefined, config.successText.replace('{target}', target.label));
      }

      async function applyTargetAction(target, action, value, targetValue, success) {
        const overrideTrigger = selection && selection.kind === 'override' ? selection.button : null;
        const updatedSlots = targetValue !== undefined ? [target.value]
          : (value === undefined ? targets.filter(eligible).map((item) => item.value) : [value]);
        pending = true;
        let completeCommand;
        commandCompletion = new Promise((resolve) => { completeCommand = resolve; });
        updateControls();
        feedback.classList.remove('is-error');
        feedback.textContent = tr('dashboard.action.pending', 'Application…');
        try {
          // Dispatch immediately. Order only the snapshots, so a slow dashboard
          // read cannot delay the operator's command or overwrite its final state.
          const ok = await executeRuntimeAction(entry, action, value, targetValue);
          if (ok) {
            feedback.textContent = success;
            if (tableRefreshPromise) await tableRefreshPromise;
            const refreshed = await refreshTable(updatedSlots);
            if (!refreshed) feedback.textContent = success + ' ' + feedback.textContent;
          } else {
            const failure = runtimeActionFeedback.get(runtimeActionKey(entry, action, value, targetValue));
            feedback.textContent = failure ? failure.message : tr('dashboard.action.error', 'Commande refusée');
            feedback.classList.add('is-error');
          }
          return { ok, error: ok ? '' : feedback.textContent };
        } finally {
          pending = false;
          completeCommand();
          updateControls();
          if (overridePanel) overridePanel.primary.focus();
          else if (overrideTrigger && overrideTrigger.isConnected) overrideTrigger.focus();
          else if (confirmationRow) confirmationButtons[1].focus();
          else close.focus();
        }
      }

      resetAll.addEventListener('click', () => {
        const target = { label: config.allLabel };
        if (config.eligibleKey) target[config.eligibleKey] = targets.some(eligible);
        selectTarget(target, allAction, undefined, resetAll);
      });
      dialog.addEventListener('cancel', (event) => {
        if (pending) event.preventDefault();
        else if (selection) {
          event.preventDefault();
          clearConfirmation();
        }
      });
      dialog.addEventListener('close', () => {
        runtimeActionDialog = null;
        runtimeActionDialogRefresh = null;
        dialog.remove();
        const currentTrigger = trigger.isConnected ? trigger
          : document.querySelector('[data-runtime-dialog-id="' + Number(entry.id) + '"]');
        if (currentTrigger) currentTrigger.focus();
      });
      dialog.showModal();
      close.focus();
      feedback.textContent = config.loadingText || tr('dashboard.action.loadingTargets', 'Chargement des équipements…');
      if (await refreshTable() && targets.length) feedback.textContent = '';
    }

    function buildDashboardDualStateTile(label, value, options) {
      let currentOptions = options || {};
      const separateActions = typeof currentOptions.onOpen === 'function';
      const switchOnly = !!currentOptions.switchOnly;
      const tile = document.createElement(!separateActions && !switchOnly && currentOptions.action ? 'label' : 'div');
      const openButton = separateActions ? buildDashboardManagementButton(
        (trigger) => currentOptions.onOpen(trigger), currentOptions.openLabel || label) : null;
      const icon = document.createElement('span');
      icon.className = 'status-dual-icon';
      icon.setAttribute('aria-hidden', 'true');
      const body = document.createElement('div');
      body.className = 'status-dual-body';
      const title = document.createElement('div');
      title.className = 'status-dual-title';
      const meta = document.createElement('div');
      meta.className = 'status-dual-meta';
      const state = document.createElement('span');
      state.className = 'status-dual-state';
      const text = document.createElement('span');
      state.appendChild(text);
      const sep = document.createElement('span');
      sep.className = 'status-dual-sep';
      sep.setAttribute('aria-hidden', 'true');
      sep.textContent = '·';
      const since = document.createElement('span');
      since.className = 'status-dual-since';
      since.hidden = true;
      meta.append(state, sep, since);
      body.append(title, meta);
      tile.append(icon, body);
      const switchView = buildFlowSwitch({
        host: separateActions || switchOnly ? undefined : tile,
        interactive: !!currentOptions.action,
        checked: value === true,
        onChange: (requested) => {
          switchView.update({ checked: view.value === true });
          if (typeof currentOptions.onAction === 'function') currentOptions.onAction(requested, switchView.input);
        }
      });
      if (separateActions || switchOnly) {
        switchView.element.classList.add('dashboard-tile-switch');
        if (openButton) tile.appendChild(openButton);
        tile.appendChild(switchView.element);
      }
      const view = { label, value, options: currentOptions, iconKind: '', update: (nextLabel, nextValue, nextOptions) => {
        currentOptions = nextOptions || {};
        view.label = nextLabel;
        view.value = nextValue;
        view.options = currentOptions;
        const stateKnown = typeof nextValue === 'boolean';
        const pending = !!currentOptions.pending;
        const feedback = currentOptions.feedback;
        const activeText = currentOptions.activeText || 'Actif';
        const inactiveText = currentOptions.inactiveText || 'Inactif';
        const unknownText = currentOptions.unknownText || 'Indisponible';
        const stateText = feedback && feedback.message ? feedback.message : pending
          ? tr('dashboard.action.pending', 'Application…')
          : stateKnown ? (nextValue ? activeText : inactiveText) : unknownText;
        const classes = ['status-dual-tile', 'flow-switch-control', stateKnown ? (nextValue ? 'is-true' : 'is-false') : 'is-empty'];
        if (currentOptions.action || separateActions) classes.push('is-action');
        if (separateActions) {
          classes.push('has-management-action');
          setRuntimeActionAttribute(openButton, 'aria-label', (currentOptions.openLabel || nextLabel) + ' — ' + nextLabel);
        }
        if (pending) classes.push('is-pending');
        if (feedback) classes.push('is-error');
        setRuntimeActionAttribute(tile, 'class', classes.join(' '));
        if (!currentOptions.action && !separateActions) {
          setRuntimeActionAttribute(tile, 'role', 'img');
          setRuntimeActionAttribute(tile, 'aria-label', nextLabel + ' : ' + stateText);
        } else {
          tile.removeAttribute('role');
          tile.removeAttribute('aria-label');
        }
        switchView.update({
          checked: stateKnown && nextValue,
          disabled: !!currentOptions.disabled || pending,
          locked: !!currentOptions.locked,
          pending,
          label: nextLabel + ' : ' + stateText,
          title: feedback && feedback.message ? feedback.message : ''
        });
        const iconKind = currentOptions.iconKind || 'equipment';
        if (view.iconKind !== iconKind) {
          icon.replaceChildren(buildRuntimeActionIcon(iconKind));
          view.iconKind = iconKind;
        }
        setRuntimeActionText(title, nextLabel);
        setRuntimeActionText(text, stateText);
        const control = currentOptions.control;
        const forced = !!(control && control.override_supported && control.control_mode === 'forced');
        let metaText = '';
        if (forced) {
          const seconds = Math.max(0, Math.floor(Number(control.override_remaining_s) || 0));
          const remaining = Math.floor(seconds / 60) + ':' + String(seconds % 60).padStart(2, '0');
          metaText = tr('dashboard.forced', 'forcé') + ' ' + remaining;
        } else {
          metaText = formatStateDurationMs(currentOptions.sinceMs) || '';
        }
        setRuntimeActionText(since, metaText);
        since.hidden = !metaText;
        since.classList.toggle('is-forced', forced);
        sep.hidden = !metaText;
      } };
      dashboardDualStateTileViews.set(tile, view);
      view.update(label, value, currentOptions);
      return tile;
    }

    function reconcileDashboardMeasureCards(container, fragment) {
      const previousCards = new Map();
      Array.from(container.children).forEach((card) => {
        if (card.dataset.runtimeCardId) previousCards.set(card.dataset.runtimeCardId, card);
      });
      const cards = Array.from(fragment.children).map((nextCard) => {
        const previousCard = previousCards.get(nextCard.dataset.runtimeCardId);
        const previous = previousCard && dashboardBooleanCardViews.get(previousCard);
        const next = dashboardBooleanCardViews.get(nextCard);
        if (!previous || !next || previous.tiles.length !== next.tiles.length ||
            !next.tiles.every((tile, index) => tile.dataset.runtimeValueId === previous.tiles[index].dataset.runtimeValueId &&
              tile.tagName === previous.tiles[index].tagName)) return nextCard;
        setRuntimeActionAttribute(previousCard, 'class', nextCard.className);
        previous.header.replaceWith(next.header);
        previous.header = next.header;
        previous.tiles.forEach((tile, index) => {
          const data = dashboardDualStateTileViews.get(next.tiles[index]);
          dashboardDualStateTileViews.get(tile).update(data.label, data.value, data.options);
        });
        return previousCard;
      });
      const retained = new Set(cards);
      Array.from(container.children).forEach((card) => { if (!retained.has(card)) card.remove(); });
      let cursor = container.firstChild;
      cards.forEach((card) => {
        if (card !== cursor) container.insertBefore(card, cursor);
        cursor = card.nextSibling;
      });
    }

    function buildRuntimeMeasureBadgeNode(entry, runtimeValue) {
      const displayConfig = runtimeMeasureDisplayConfig(entry);
      let text = formatRuntimeMeasureValue(entry, runtimeValue);
      if (String(entry.type || '') === 'bool') {
        if (!runtimeValue || runtimeValue.status === 'not_found' || runtimeValue.status === 'unavailable') {
          text = String(displayConfig.unknownText || 'Indisponible');
        } else {
          text = runtimeValue.value
            ? String(displayConfig.activeText || 'Actif')
            : String(displayConfig.inactiveText || 'Arret');
        }
      }
      const badge = document.createElement('span');
      badge.className = 'status-chip';
      const badgeLabel = String(displayConfig.badgeLabel || '').trim();
      badge.textContent = badgeLabel ? (badgeLabel + ' : ' + text) : text;
      return badge;
    }

    function runtimeMeasureFlagRole(entry) {
      const displayConfig = runtimeMeasureDisplayConfig(entry);
      const role = String(displayConfig.flagRole || '').trim().toLowerCase();
      if (role === 'active' || role === 'resettable' || role === 'condition') return role;
      return '';
    }

    function runtimeMeasureFlagColumnLabel(entry) {
      const displayConfig = runtimeMeasureDisplayConfig(entry);
      const explicit = String(displayConfig.columnLabel || '').trim();
      if (explicit) return explicit;
      const role = runtimeMeasureFlagRole(entry);
      if (role === 'active') return 'Act.';
      if (role === 'resettable') return 'Reset';
      if (role === 'condition') return 'Cond.';
      return runtimeMeasureDisplayLabel(entry);
    }

    function normalizeRuntimeMeasureFlags(entry) {
      const rawFlags = Array.isArray(entry && entry.flags) ? entry.flags : [];
      return rawFlags
        .map((flag, index) => {
          const mask = Number(flag && flag.mask);
          const label = String(flag && flag.label ? flag.label : '').trim();
          if (!Number.isFinite(mask) || mask <= 0 || !label) return null;
          return {
            mask: Math.trunc(mask),
            label,
            order: Number.isFinite(Number(flag && flag.order)) ? Number(flag.order) : index
          };
        })
        .filter((flag) => !!flag)
        .sort((left, right) => left.order - right.order);
    }

    function runtimeMeasureMaskValue(runtimeValue) {
      if (!runtimeValue || runtimeValue.status === 'not_found' || runtimeValue.status === 'unavailable') {
        return null;
      }
      const value = Number(runtimeValue.value);
      if (!Number.isFinite(value)) return null;
      return Math.trunc(value);
    }

    function mergeRuntimeAlarmFlags(entries) {
      const byMask = new Map();

      (entries || []).forEach((entry) => {
        normalizeRuntimeMeasureFlags(entry).forEach((flag) => {
          if (!flag || !Number.isFinite(Number(flag.mask))) return;
          const mask = Math.trunc(Number(flag.mask));
          if (mask <= 0) return;
          const existing = byMask.get(mask);
          if (!existing) {
            byMask.set(mask, flag);
            return;
          }
          if ((!existing.label || !existing.label.trim()) && flag.label && flag.label.trim()) {
            byMask.set(mask, flag);
          }
        });
      });

      return Array.from(byMask.values())
        .sort((left, right) => {
          const leftOrder = Number.isFinite(Number(left && left.order)) ? Number(left.order) : 9999;
          const rightOrder = Number.isFinite(Number(right && right.order)) ? Number(right.order) : 9999;
          if (leftOrder !== rightOrder) return leftOrder - rightOrder;
          return Number(left.mask) - Number(right.mask);
        });
    }

    function buildRuntimeMeasureFlagCell(value, label, columnLabel) {
      const known = typeof value === 'boolean';
      const state = known ? (value ? 'is-true' : 'is-false') : 'is-empty';
      const marker = document.createElement('span');
      marker.className = 'status-flag-check ' + state;
      marker.textContent = known ? (value ? iconCheckText() : '') : '?';
      marker.setAttribute(
        'aria-label',
        label + ' / ' + columnLabel + ' : ' + (known ? (value ? 'oui' : 'non') : 'indisponible')
      );
      return marker;
    }

    function isRuntimeAlarmGroup(group) {
      if (!group) return false;
      if (String(group.domainKey || '').trim().toLowerCase() !== 'alarm') return false;
      return String(group.groupKey || '').trim().localeCompare('Alarmes', 'fr', { sensitivity: 'base' }) === 0;
    }

    function decorateDashboardAlarmTile(tile, conditionValue, latchValue) {
      const conditionKnown = typeof conditionValue === 'boolean';
      const latchKnown = typeof latchValue === 'boolean';
      if (!conditionKnown || !latchKnown) {
        tile.classList.add('is-empty');
        return;
      }
      if (conditionValue && latchValue) {
        tile.classList.add('is-active');
        return;
      }
      if (!conditionValue && latchValue) {
        tile.classList.add('is-latched');
        return;
      }
      if (!conditionValue && !latchValue) {
        tile.classList.add('is-ok');
        return;
      }
      tile.classList.add('is-condition-only');
    }

    function dashboardAlarmStateText(conditionValue, latchValue) {
      if (typeof conditionValue !== 'boolean' || typeof latchValue !== 'boolean') {
        return tr('dashboard.alarm.unknown', 'Indisponible');
      }
      if (conditionValue && latchValue) return tr('dashboard.alarm.active', 'Alarme active');
      if (!conditionValue && latchValue) return tr('dashboard.alarm.latched', 'À acquitter');
      if (conditionValue) return tr('dashboard.alarm.conditionActive', 'Condition active');
      return tr('dashboard.alarm.normal', 'Normal');
    }

    function buildDashboardAlarmTile(options) {
      const opts = options && typeof options === 'object' ? options : {};
      const label = String(opts.label || tr('dashboard.alarm.default', 'Alarme'));
      const tile = document.createElement('div');
      tile.className = 'status-alarm-slot';
      decorateDashboardAlarmTile(tile, opts.conditionValue, opts.latchValue);
      tile.setAttribute('aria-label', label + ', condition '
        + (opts.conditionValue === null ? '?' : (opts.conditionValue ? 'ON' : 'OFF'))
        + ', latch ' + (opts.latchValue === null ? '?' : (opts.latchValue ? 'ON' : 'OFF')));
      const title = document.createElement('div');
      title.className = 'status-alarm-slot-title';
      title.textContent = label;
      tile.appendChild(title);
      const value = document.createElement('div');
      value.className = 'status-alarm-slot-value';
      value.textContent = dashboardAlarmStateText(opts.conditionValue, opts.latchValue);
      tile.appendChild(value);
      const sinceText = formatStateSinceText(opts.sinceMs);
      if (sinceText) {
        const since = document.createElement('div');
        since.className = 'status-alarm-slot-since';
        since.textContent = sinceText;
        tile.appendChild(since);
      }
      if (typeof opts.onOpen === 'function') {
        tile.classList.add('has-management-action');
        tile.appendChild(buildDashboardManagementButton(opts.onOpen, (opts.openLabel || label) + ' — ' + label));
      }
      return tile;
    }

    function buildRuntimeAlarmGrid(entries, valueById, management = {}) {
      const columnsByRole = new Map();
      const flagDefs = mergeRuntimeAlarmFlags(entries);

      (entries || []).forEach((entry) => {
        const role = runtimeMeasureFlagRole(entry);
        if (!role || columnsByRole.has(role)) return;
        columnsByRole.set(role, entry);
      });

      const activeEntry = columnsByRole.get('active') || null;
      const conditionEntry = columnsByRole.get('condition') || null;
      if (!flagDefs.length || (!activeEntry && !conditionEntry)) return null;

      const activeMaskValue = activeEntry ? runtimeMeasureMaskValue(valueById.get(Number(activeEntry.id))) : null;
      const conditionMaskValue = conditionEntry ? runtimeMeasureMaskValue(valueById.get(Number(conditionEntry.id))) : null;
      const maxSlots = Math.min(flagDefs.length, 8);

      const grid = document.createElement('div');
      grid.className = 'status-alarm-slot-grid';

      for (let index = 0; index < maxSlots; index += 1) {
        const flag = flagDefs[index];
        const latchValue = activeMaskValue === null ? null : ((activeMaskValue & flag.mask) !== 0);
        const conditionValue = conditionMaskValue === null ? null : ((conditionMaskValue & flag.mask) !== 0);
        const tile = buildDashboardAlarmTile({
          ...management,
          label: flag.label,
          conditionValue: conditionValue,
          latchValue: latchValue
        });
        grid.appendChild(tile);
      }

      return grid;
    }

    function buildPoolAlarmSlotsGrid(slots, management = {}) {
      const cleanSlots = Array(8).fill(null);
      if (Array.isArray(slots)) {
        slots.forEach((slot) => {
          const idx = Number(slot && slot.slot);
          if (Number.isInteger(idx) && idx >= 0 && idx < 8) cleanSlots[idx] = slot;
        });
      }

      const grid = document.createElement('div');
      grid.className = 'status-alarm-slot-grid';

      for (let i = 0; i < 8; i += 1) {
        const slot = cleanSlots[i] || null;
        const enabled = !!(slot && slot.enabled);
        if (!enabled) continue;

        const latchValue = enabled && slot.available ? !!slot.latched : null;
        const conditionValue = enabled && slot.available && slot.conditionKnown ? !!slot.conditionTrue : null;
        const tile = buildDashboardAlarmTile({
          ...management,
          label: slot && slot.label ? slot.label : tr('dashboard.alarm.default', 'Alarme'),
          conditionValue: conditionValue,
          latchValue: latchValue,
          sinceMs: slot && Number.isFinite(Number(slot.sinceMs)) ? Number(slot.sinceMs) : null
        });
        grid.appendChild(tile);
      }

      return grid;
    }

    function buildRuntimeMeasureFlagsTable(entries, valueById) {
      const columnsByRole = new Map();
      let flagDefs = [];

      (entries || []).forEach((entry) => {
        const role = runtimeMeasureFlagRole(entry);
        if (!role || columnsByRole.has(role)) return;
        columnsByRole.set(role, entry);
        if (!flagDefs.length) {
          flagDefs = normalizeRuntimeMeasureFlags(entry);
        }
      });

      if (!flagDefs.length || columnsByRole.size === 0) return null;

      const orderedColumns = ['active', 'condition']
        .map((role) => ({ role, entry: columnsByRole.get(role) || null }))
        .filter((column) => !!column.entry);
      if (!orderedColumns.length) return null;

      const table = document.createElement('table');
      table.className = 'status-flag-table';

      const thead = document.createElement('thead');
      const headRow = document.createElement('tr');
      const nameHead = document.createElement('th');
      nameHead.scope = 'col';
      nameHead.textContent = 'Alarme';
      headRow.appendChild(nameHead);
      orderedColumns.forEach((column) => {
        const th = document.createElement('th');
        th.scope = 'col';
        th.textContent = runtimeMeasureFlagColumnLabel(column.entry);
        headRow.appendChild(th);
      });
      thead.appendChild(headRow);
      table.appendChild(thead);

      const tbody = document.createElement('tbody');
      flagDefs.forEach((flag) => {
        const row = document.createElement('tr');
        const labelCell = document.createElement('th');
        labelCell.scope = 'row';
        labelCell.textContent = flag.label;
        row.appendChild(labelCell);

        orderedColumns.forEach((column) => {
          const runtimeValue = valueById.get(Number(column.entry.id));
          const maskValue = runtimeMeasureMaskValue(runtimeValue);
          const cell = document.createElement('td');
          const enabled = maskValue === null ? null : ((maskValue & flag.mask) !== 0);
          cell.appendChild(buildRuntimeMeasureFlagCell(enabled, flag.label, runtimeMeasureFlagColumnLabel(column.entry)));
          row.appendChild(cell);
        });

        tbody.appendChild(row);
      });
      table.appendChild(tbody);
      return table;
    }

    function decorateDashboardMeasureCard(card, domainKey) {
      if (!card) return card;
      const cleanDomain = normalizeRuntimeMeasureDomainKey(domainKey);
      if (!cleanDomain) return card;
      card.dataset.runtimeDomain = cleanDomain;
      card.classList.toggle('is-mobile-selected', cleanDomain === selectedMobileMeasureDomain);
      return card;
    }

    function appendRuntimeCardActions(card, entries) {
      const actionFooter = document.createElement('div');
      actionFooter.className = 'runtime-card-actions';
      entries.forEach((entry) => {
        const actionButton = buildRuntimeActionDialogButton(entry);
        if (actionButton) actionFooter.appendChild(actionButton);
      });
      if (!actionFooter.childElementCount) return;
      card.classList.add('has-runtime-actions');
      const header = card.querySelector('.dashboard-measure-card-head');
      if (header) header.appendChild(actionFooter);
      else card.appendChild(actionFooter);
    }

    function buildPoolMeasureCards(entries, values, options) {
      const fragment = document.createDocumentFragment();
      const opts = options && typeof options === 'object' ? options : {};
      const sondeSlots = Array.isArray(opts.sondeSlots) ? opts.sondeSlots : [];
      const alarmSlots = Array.isArray(opts.alarmSlots) ? opts.alarmSlots : [];
      const valueById = new Map();
      (values || []).forEach((item) => {
        const id = Number(item && item.id);
        if (Number.isFinite(id)) valueById.set(id, item);
      });

      const groups = [];
      const groupsByName = new Map();
      (entries || []).forEach((entry) => {
        const domainKey = String(entry.domain || 'runtime');
        const groupKey = String(entry.group || '').trim();
        const cardKey = domainKey + '::' + groupKey;
        const cardTitle = formatRuntimeGroupCardTitle(domainKey, groupKey);
        let group = groupsByName.get(cardKey);
        if (!group) {
          group = { name: cardTitle, domainKey, groupKey, entries: [] };
          groupsByName.set(cardKey, group);
          groups.push(group);
        }
        group.entries.push(entry);
      });
      if ((sondeSlots.length || opts.domainKey === 'sondes') &&
          !groups.some((group) => String(group.domainKey).toLowerCase() === 'sondes')) {
        groups.push({ name: formatRuntimeDomainLabel('sondes'), domainKey: 'sondes', groupKey: 'Sondes', entries: [] });
      }
      if (alarmSlots.length && !groups.some((group) => String(group.domainKey).toLowerCase() === 'alarm')) {
        groups.push({ name: formatRuntimeDomainLabel('alarm'), domainKey: 'alarm', groupKey: 'Alarmes', entries: [] });
      }

      groups.forEach((group) => {
        const card = document.createElement('div');
        card.className =
          'status-card status-card-runtime'
          + ' status-card-runtime-domain-' + runtimeMeasureCssSlug(group.domainKey)
          + ' status-card-runtime-group-' + runtimeMeasureCssSlug(group.groupKey);
        decorateDashboardMeasureCard(card, group.domainKey);
        const cleanGroupDomain = String(group.domainKey || '').trim().toLowerCase();
        const isPoolEquipmentGroup = cleanGroupDomain === 'equipements' || cleanGroupDomain === 'equipment';
        const isPoolSondesGroup = isPoolSondesGroupKey(group.domainKey, group.groupKey);
        const isPoolAlarmGroup = cleanGroupDomain === 'alarm';
        const managementLayout = isPoolEquipmentGroup ? 'equipment-management' : isPoolAlarmGroup ? 'alarm-management' : null;
        const managementEntry = managementLayout && (entries || []).find((entry) =>
          runtimeMeasureDisplayConfig(entry).actionDialog?.layout === managementLayout);
        const managementConfig = managementEntry && runtimeMeasureDisplayConfig(managementEntry).actionDialog;
        const management = managementConfig ? {
          onOpen: (trigger) => openRuntimeActionDialog(managementEntry, managementConfig, trigger),
          openLabel: managementConfig.buttonText
        } : {};
        const groupDisplayOptions = {
          ...(isPoolEquipmentGroup ? {} : management),
          switchOnly: isPoolEquipmentGroup,
          displayLabelResolver: (entry) => runtimeMeasureDisplayLabel(entry),
          booleanTexts: isPoolEquipmentGroup
            ? {
              activeText: 'Marche',
              inactiveText: 'Arrêt'
            }
            : cleanGroupDomain === 'mode'
              ? {
                activeText: 'Actif',
                inactiveText: 'Inactif'
              }
              : null
        };

        card.appendChild(buildDashboardMeasureCardHeader(group.domainKey, group.name));

        if (isPoolSondesGroup) {
          const actionFooter = document.createElement('div');
          actionFooter.className = 'runtime-card-actions';
          const manageButton = document.createElement('button');
          manageButton.type = 'button';
          manageButton.className = 'secondary runtime-action-dialog-trigger';
          manageButton.textContent = tr('dashboard.action.manage', 'Gérer');
          manageButton.setAttribute('aria-haspopup', 'dialog');
          manageButton.addEventListener('click', () => {
            runAsyncTaskSafely(() => openWebSondeManagementDialog(manageButton));
          });
          actionFooter.appendChild(manageButton);
          card.querySelector('.dashboard-measure-card-head').appendChild(actionFooter);
          card.appendChild(buildPoolSondeSlotsGrid(sondeSlots));
          fragment.appendChild(card);
          return;
        }
        if (isPoolAlarmGroup && alarmSlots.length) {
          card.appendChild(buildPoolAlarmSlotsGrid(alarmSlots, management));
          appendRuntimeCardActions(card, group.entries);
          fragment.appendChild(card);
          return;
        }

        const badgeNodes = [];
        const horizGaugeRows = [];
        const booleanNodes = [];
        const flagEntries = [];
        const valueRows = [];

        group.entries.forEach((entry) => {
          if (runtimeMeasureDisplayConfig(entry).showValue === false) return;
          const runtimeValue = valueById.get(Number(entry.id));
          const display = runtimeMeasureDisplayKind(entry);
          if (display === 'badge') {
            badgeNodes.push(buildRuntimeMeasureBadgeNode(entry, runtimeValue));
            return;
          }
          if (display === 'threshold') {
            const thresholdNode = buildRuntimeMeasureThresholdNode(entry, runtimeValue);
            if (thresholdNode) {
              valueRows.push([
                runtimeMeasureResolvedLabel(entry, groupDisplayOptions),
                thresholdNode
              ]);
              return;
            }
          }
          if (display === 'horiz-gauge') {
            horizGaugeRows.push([
              runtimeMeasureResolvedLabel(entry, groupDisplayOptions),
              buildRuntimeMeasureHorizGaugeNode(entry, runtimeValue)
            ]);
            return;
          }
          if (display === 'boolean') {
            booleanNodes.push(buildRuntimeMeasureBooleanNode(entry, runtimeValue, groupDisplayOptions));
            return;
          }
          if (display === 'flags') {
            flagEntries.push(entry);
            return;
          }
          const thresholdNode = buildRuntimeMeasureThresholdNode(entry, runtimeValue);
          valueRows.push([
            runtimeMeasureResolvedLabel(entry, groupDisplayOptions),
            thresholdNode || formatRuntimeMeasureValue(entry, runtimeValue)
          ]);
        });

        if (badgeNodes.length) {
          const badgeRow = document.createElement('div');
          badgeRow.className = 'status-chip-row';
          badgeNodes.forEach((node) => badgeRow.appendChild(node));
          card.appendChild(badgeRow);
        }

        if (booleanNodes.length) {
          const stateGrid = buildFlowReadonlyStateGrid(booleanNodes);
          if (stateGrid) card.appendChild(stateGrid);
        }

        if (flagEntries.length) {
          if (isRuntimeAlarmGroup(group)) {
            const alarmGrid = alarmSlots.length
              ? buildPoolAlarmSlotsGrid(alarmSlots, management)
              : buildRuntimeAlarmGrid(flagEntries, valueById, management);
            if (alarmGrid) {
              card.appendChild(alarmGrid);
            } else {
              const flagTable = buildRuntimeMeasureFlagsTable(flagEntries, valueById);
              if (flagTable) card.appendChild(flagTable);
            }
          } else {
            const flagTable = buildRuntimeMeasureFlagsTable(flagEntries, valueById);
            if (flagTable) card.appendChild(flagTable);
          }
        }

        if (horizGaugeRows.length || valueRows.length) {
          const kv = document.createElement('div');
          kv.className = 'status-kv';
          horizGaugeRows.forEach((row) => appendFlowStatusRow(kv, row[0], row[1]));
          valueRows.forEach((row) => appendFlowStatusRow(kv, row[0], row[1]));
          card.appendChild(kv);
        }

        appendRuntimeCardActions(card, group.entries);

        // Boolean cards retain their controls across reads so native CSS
        // transitions can complete while values, pending state and commands change.
        if (booleanNodes.length && !badgeNodes.length && !flagEntries.length && !horizGaugeRows.length && !valueRows.length) {
          card.dataset.runtimeCardId = String(Number(group.entries[0].id));
          dashboardBooleanCardViews.set(card, { header: card.firstElementChild, tiles: booleanNodes });
        }

        fragment.appendChild(card);
      });
      return fragment;
    }

    function renderMeasureDomainTabs() {
      if (!poolMeasuresDomains) return;
      const tabs = Array.from(poolMeasuresDomains.children);
      if (tabs.length === runtimeMeasureDomainKeys.length &&
          tabs.every((tab, index) => tab.dataset.domain === runtimeMeasureDomainKeys[index])) {
        runtimeMeasureDomainKeys.forEach((domainKey, index) => {
          const tab = tabs[index];
          const selected = domainKey === selectedMobileMeasureDomain;
          const state = poolMeasureDomainState[domainKey];
          tab.classList.toggle('is-selected', selected);
          tab.classList.toggle('is-loading', !!state.loading);
          tab.setAttribute('aria-selected', selected ? 'true' : 'false');
          tab.tabIndex = selected ? 0 : -1;
          const shortText = formatRuntimeDomainTabLabel(domainKey);
          if (tab.textContent !== shortText) tab.textContent = shortText;
          const fullText = formatRuntimeDomainLabel(domainKey);
          if (tab.title !== fullText) tab.title = fullText;
          if (tab.getAttribute('aria-label') !== fullText) tab.setAttribute('aria-label', fullText);
        });
        return;
      }
      poolMeasuresDomains.innerHTML = '';
      runtimeMeasureDomainKeys.forEach((domainKey, index) => {
        const state = poolMeasureDomainState[domainKey];
        const selected = domainKey === selectedMobileMeasureDomain;
        const button = document.createElement('button');
        button.type = 'button';
        button.className = 'measure-domain-tab' + (selected ? ' is-selected' : '') + (state.loading ? ' is-loading' : '');
        button.id = 'measureDomainTab-' + domainKey;
        button.dataset.domain = domainKey;
        button.setAttribute('role', 'tab');
        button.setAttribute('aria-selected', selected ? 'true' : 'false');
        button.setAttribute('aria-controls', 'poolMeasuresGrid');
        button.tabIndex = selected ? 0 : -1;
        const fullLabel = formatRuntimeDomainLabel(domainKey);
        button.textContent = formatRuntimeDomainTabLabel(domainKey);
        button.setAttribute('aria-label', fullLabel);
        button.title = fullLabel;
        button.addEventListener('click', () => {
          selectMobileMeasureDomain(domainKey);
        });
        button.addEventListener('keydown', (event) => {
          if (event.key !== 'ArrowLeft' && event.key !== 'ArrowRight' && event.key !== 'Home' && event.key !== 'End') return;
          event.preventDefault();
          let nextIndex = index;
          if (event.key === 'Home') nextIndex = 0;
          if (event.key === 'End') nextIndex = runtimeMeasureDomainKeys.length - 1;
          if (event.key === 'ArrowLeft') nextIndex = (index - 1 + runtimeMeasureDomainKeys.length) % runtimeMeasureDomainKeys.length;
          if (event.key === 'ArrowRight') nextIndex = (index + 1) % runtimeMeasureDomainKeys.length;
          const nextDomain = runtimeMeasureDomainKeys[nextIndex];
          selectMobileMeasureDomain(nextDomain);
          const nextTab = document.getElementById('measureDomainTab-' + nextDomain);
          if (nextTab) nextTab.focus();
        });
        poolMeasuresDomains.appendChild(button);
      });
    }

    function selectMobileMeasureDomain(domainKey) {
      const cleanDomain = normalizeRuntimeMeasureDomainKey(domainKey);
      if (!cleanDomain) return;
      selectedMobileMeasureDomain = cleanDomain;
      renderMeasureDomainTabs();
      Object.entries(dashboardDomainContainers()).forEach(([containerDomain, container]) => {
        if (!container) return;
        Array.from(container.children).forEach((card) => {
          card.classList.toggle('is-mobile-selected', containerDomain === cleanDomain);
        });
      });
    }

    function poolMeasureDomainHasRenderableData(domainKey, state) {
      const cleanDomain = normalizeRuntimeMeasureDomainKey(domainKey);
      const domainState = state && typeof state === 'object' ? state : null;
      if (!cleanDomain || !domainState) return false;
      if (cleanDomain === 'sondes' && Array.isArray(domainState.sondeSlots) && domainState.sondeSlots.length > 0) return true;
      if (cleanDomain === 'alarm' && Array.isArray(domainState.alarmSlots) && domainState.alarmSlots.length > 0) return true;
      return Array.isArray(domainState.entries) && domainState.entries.length > 0;
    }

    function buildDashboardRuntimeSkeletonCard(domainKey) {
      const card = document.createElement('div');
      card.className = 'status-card status-card-runtime status-card-skeleton';
      decorateDashboardMeasureCard(card, domainKey);

      const head = document.createElement('div');
      head.className = 'dashboard-runtime-skeleton-head';
      head.appendChild(createSkeletonLine('dashboard-runtime-skeleton-icon', 0));
      head.appendChild(createSkeletonLine('dashboard-runtime-skeleton-title', 0));
      card.appendChild(head);

      const grid = document.createElement('div');
      grid.className = 'dashboard-runtime-skeleton-grid';
      const tileCount = domainKey === 'alarm' || domainKey === 'sondes' ? 4 : 3;
      for (let index = 0; index < tileCount; index += 1) {
        grid.appendChild(createSkeletonLine('dashboard-runtime-skeleton-tile', 0));
      }
      card.appendChild(grid);
      return card;
    }

    function dashboardDomainContainers() {
      return {
        equipements: dashEquip,
        sondes: dashSondes,
        alarm: dashSecurity
      };
    }

    function buildDashboardDomainFragment(domainKey) {
      const fragment = document.createDocumentFragment();
      const state = poolMeasureDomainState[domainKey];
      const hasRenderableData = poolMeasureDomainHasRenderableData(domainKey, state);
      if (state.loading && !hasRenderableData) {
        fragment.appendChild(buildDashboardRuntimeSkeletonCard(domainKey));
        return fragment;
      }
      if (state.error && !hasRenderableData) {
        const card = document.createElement('div');
        card.className = 'status-card';
        decorateDashboardMeasureCard(card, domainKey);
        const summary = document.createElement('p');
        summary.className = 'status-card-summary';
        summary.textContent = state.error;
        card.appendChild(buildDashboardMeasureCardHeader(domainKey));
        card.appendChild(summary);
        fragment.appendChild(card);
        return fragment;
      }
      if (!state.entries.length && !hasRenderableData && domainKey !== 'sondes') {
        const card = document.createElement('div');
        card.className = 'status-card';
        decorateDashboardMeasureCard(card, domainKey);
        const summary = document.createElement('p');
        summary.className = 'status-card-summary';
        summary.textContent = tr('dashboard.empty.domainNoRuntime', 'Aucune valeur runtime exposee pour ce domaine.');
        card.appendChild(buildDashboardMeasureCardHeader(domainKey));
        card.appendChild(summary);
        fragment.appendChild(card);
        return fragment;
      }
      if (domainKey === 'alarm') {
        fragment.appendChild(buildDashboardAlarmCard(state.entries, state.alarmSlots));
        return fragment;
      }
      fragment.appendChild(buildPoolMeasureCards(state.entries, state.values, {
        domainKey: domainKey,
        sondeSlots: state.sondeSlots,
        alarmSlots: state.alarmSlots
      }));
      return fragment;
    }

    // Alarms are shown as a compact summary (like the reference proposal) that can be
    // expanded to reveal the individual protections, keeping the "Gérer les alarmes" action.
    function buildDashboardAlarmCard(entries, alarmSlots) {
      const card = document.createElement('div');
      card.className = 'status-card status-card-runtime status-card-runtime-domain-alarm';
      decorateDashboardMeasureCard(card, 'alarm');

      const enabledSlots = (Array.isArray(alarmSlots) ? alarmSlots : []).filter((slot) => slot && slot.enabled);
      const activeCount = enabledSlots.filter((slot) => slot.conditionTrue === true || slot.latched === true).length;

      const managementEntry = (entries || []).find((entry) => {
        const cfg = runtimeMeasureDisplayConfig(entry);
        return cfg.actionDialog && cfg.actionDialog.layout === 'alarm-management';
      });

      const head = buildDashboardMeasureCardHeader('alarm');
      if (managementEntry) {
        const actions = document.createElement('div');
        actions.className = 'runtime-card-actions';
        const button = buildRuntimeActionDialogButton(managementEntry);
        if (button) actions.appendChild(button);
        if (actions.childElementCount) head.appendChild(actions);
      }
      card.appendChild(head);

      const summary = document.createElement('div');
      summary.className = 'dash-alarm-summary ' + (activeCount ? 'is-alert' : 'is-ok');
      const badge = document.createElement('span');
      badge.className = 'dash-alarm-summary-badge';
      badge.setAttribute('aria-hidden', 'true');
      badge.textContent = activeCount ? '!' : '✓';
      const copy = document.createElement('span');
      copy.className = 'dash-alarm-summary-copy';
      const title = document.createElement('span');
      title.className = 'dash-alarm-summary-title';
      title.textContent = enabledSlots.length + ' ' + tr('dashboard.alarms.monitored', 'alarmes surveillées');
      const state = document.createElement('span');
      state.className = 'dash-alarm-summary-state';
      state.textContent = activeCount
        ? tr('dashboard.alarms.activeCount', '{count} en alerte').replace('{count}', String(activeCount))
        : tr('dashboard.alarms.allNormal', 'Tout est normal');
      copy.appendChild(title);
      copy.appendChild(state);
      summary.appendChild(badge);
      summary.appendChild(copy);
      card.appendChild(summary);
      return card;
    }

    function renderPoolMeasuresGrid(changedDomain) {
      // Only repaint the domain whose runtime snapshot changed. Full redraws
      // remain available for locale/theme changes and explicit UI updates.
      const domain = normalizeRuntimeMeasureDomainKey(changedDomain);
      Object.entries(dashboardDomainContainers()).forEach(([domainKey, container]) => {
        if (!container || (domain && domainKey !== domain)) return;
        reconcileDashboardMeasureCards(container, buildDashboardDomainFragment(domainKey));
      });
      if (!domain || domain === 'sondes') renderDashboardGauges();
      if (!domain || domain === 'mode') renderDashboardModeControl();
    }

    // The header and ConfigStore select share one atomic operating-mode value.
    const poolOperatingModes = Object.freeze({ manual: 0, auto: 1, winter: 2 });

    function dashboardOperatingMode() {
      const state = poolMeasureDomainState.mode;
      const entry = state?.entries?.find(item => item.key === 'pool.operating_mode');
      const runtime = state?.values?.find(item => Number(item.id) === Number(entry?.id));
      return { entry, value: runtime?.value };
    }

    function renderDashboardModeControl() {
      const { value } = dashboardOperatingMode();
      const known = Number.isInteger(value) && Object.values(poolOperatingModes).includes(value);
      dashModeButtons.forEach(button => {
        const selected = known && poolOperatingModes[button.dataset.mode] === value;
        button.classList.toggle('is-selected', selected);
        button.setAttribute('aria-pressed', selected ? 'true' : 'false');
        button.disabled = !!runtimeActionBusyKey || !known;
      });
    }

    async function applyDashboardMode(mode) {
      const { entry, value } = dashboardOperatingMode();
      const requested = poolOperatingModes[mode];
      const action = entry?.actions?.find(item => item.id === 'set');
      if (!entry || !action || !Number.isInteger(requested) || requested === value) return;
      await executeRuntimeAction(entry, action, requested);
    }

    function formatDashboardGaugeRange(value) {
      const n = Number(value);
      if (!Number.isFinite(n)) return String(value);
      return Number.isInteger(n) ? String(n) : n.toFixed(1);
    }

    // Four stable hero measurements, independent of sensor availability and
    // the user-configurable TFT dashboard slots. No unrelated fallback.
    const dashboardGaugeDefs = Object.freeze([
      Object.freeze({ id: 2201, key: 'pool.water_temp', fr: 'Eau', en: 'Water', unit: '°C', decimals: 1, accent: '#46d3ee' }),
      Object.freeze({ id: 2202, key: 'pool.air_temp', fr: 'Air', en: 'Air', unit: '°C', decimals: 1, accent: '#76a9e4' }),
      Object.freeze({ id: 2203, key: 'pool.ph', fr: 'pH', en: 'pH', unit: '', decimals: 1, accent: '#4fd1a5' }),
      Object.freeze({ id: 2204, key: 'pool.orp', fr: 'ORP', en: 'ORP', unit: 'mV', decimals: 0, accent: '#ffb057' })
    ]);

    function buildDashboardGauge(slot, accent) {
      const parts = splitPoolSondeValue(slot);
      const numeric = Number(String(parts.value).replace(',', '.'));
      const hasRange = Number.isFinite(slot.rangeMin) && Number.isFinite(slot.rangeMax) && slot.rangeMax > slot.rangeMin;

      const wrap = document.createElement('div');
      wrap.className = 'dash-gauge-wrap';
      wrap.dataset.gaugeKey = slot.key;
      if (!slot.available) wrap.classList.add('is-unavailable');

      const ring = document.createElement('div');
      ring.className = 'dash-gauge';
      ring.style.setProperty('--dash-gauge-accent', accent);
      let deg = 0;
      if (hasRange && Number.isFinite(numeric)) {
        const ratio = Math.max(0, Math.min(1, (numeric - slot.rangeMin) / (slot.rangeMax - slot.rangeMin)));
        deg = Math.round(ratio * 270);
      }
      ring.style.setProperty('--dash-gauge-deg', deg + 'deg');

      const inner = document.createElement('span');
      inner.className = 'dash-gauge-in';
      const value = document.createElement('span');
      value.className = 'dash-gauge-val';
      value.textContent = parts.value;
      inner.appendChild(value);
      if (parts.unit) {
        const unit = document.createElement('span');
        unit.className = 'dash-gauge-unit';
        unit.textContent = parts.unit;
        inner.appendChild(unit);
      }
      ring.appendChild(inner);

      const name = document.createElement('span');
      name.className = 'dash-gauge-name';
      name.textContent = String(slot.label || '').trim();

      wrap.appendChild(ring);
      wrap.appendChild(name);
      return wrap;
    }

    function resolveDashboardGauge(def, state) {
      const label = webUiLocale === 'en' ? def.en : def.fr;
      const entries = Array.isArray(state?.gaugeEntries) ? state.gaugeEntries : [];
      const entry = entries.find((candidate) => candidate.key === def.key || Number(candidate.id) === def.id);
      const values = Array.isArray(state?.gaugeValues) ? state.gaugeValues : [];
      const runtime = values.find((candidate) => Number(candidate.id) === def.id);
      const slots = Array.isArray(state?.sondeSlots) ? state.sondeSlots : [];
      const slot = slots.find((candidate) =>
        candidate && (candidate.key === def.key || Number(candidate.runtimeUiId) === def.id));
      const hasRuntimeValue = !!runtime && runtime.status !== 'unavailable' &&
        runtime.status !== 'not_found' && runtime.value !== undefined &&
        runtime.value !== null && runtime.value !== '' && Number.isFinite(Number(runtime.value));
      // The runtime API is authoritative: it reports the circulation gate even
      // when a TFT dashboard slot is disabled, absent or has cached text.
      const available = runtime ? hasRuntimeValue : !!(slot && slot.available);
      const precision = Number.isInteger(Number(entry?.decimals)) &&
        Number(entry.decimals) >= 0 && Number(entry.decimals) <= 6
        ? Number(entry.decimals) : def.decimals;
      const value = available
        ? (runtime ? formatRuntimeFloatValue(Number(runtime.value), precision) : String(slot.value || ''))
        : '';
      const range = entry ? poolSondeRangeFromEntry(entry) : null;
      return {
        key: def.key,
        label,
        value,
        unit: available ? String(entry?.unit || slot?.unit || def.unit) : '',
        available,
        rangeMin: slot?.rangeMin ?? range?.min,
        rangeMax: slot?.rangeMax ?? range?.max
      };
    }


    // Four stable gauge nodes: change values, ranges and availability directly.
    function updateDashboardGaugeNode(wrap, slot) {
      const ring = wrap.querySelector('.dash-gauge');
      const value = wrap.querySelector('.dash-gauge-val');
      const inner = wrap.querySelector('.dash-gauge-in');
      const name = wrap.querySelector('.dash-gauge-name');
      if (!ring || !value || !inner || !name) return false;
      const parts = splitPoolSondeValue(slot);
      const numeric = Number(String(parts.value).replace(',', '.'));
      const hasRange = Number.isFinite(slot.rangeMin) && Number.isFinite(slot.rangeMax) &&
        slot.rangeMax > slot.rangeMin;
      let deg = 0;
      if (hasRange && Number.isFinite(numeric)) {
        const ratio = Math.max(0, Math.min(1, (numeric - slot.rangeMin) / (slot.rangeMax - slot.rangeMin)));
        deg = Math.round(ratio * 270);
      }
      const degrees = deg + 'deg';
      if (ring.style.getPropertyValue('--dash-gauge-deg') !== degrees) {
        ring.style.setProperty('--dash-gauge-deg', degrees);
      }
      wrap.classList.toggle('is-unavailable', !slot.available);
      if (value.textContent !== parts.value) value.textContent = parts.value;
      const oldUnit = inner.querySelector('.dash-gauge-unit');
      if (parts.unit) {
        if (oldUnit) {
          if (oldUnit.textContent !== parts.unit) oldUnit.textContent = parts.unit;
        } else {
          const unit = document.createElement('span');
          unit.className = 'dash-gauge-unit';
          unit.textContent = parts.unit;
          inner.appendChild(unit);
        }
      } else if (oldUnit) {
        oldUnit.remove();
      }
      const nextName = String(slot.label || '').trim();
      if (name.textContent !== nextName) name.textContent = nextName;
      return true;
    }

    function renderDashboardGauges() {
      if (!dashGauges) return;
      const state = poolMeasureDomainState.sondes;
      dashboardGaugeDefs.forEach((def, index) => {
        const slot = resolveDashboardGauge(def, state);
        const previous = dashGauges.children[index];
        if (previous && previous.dataset.gaugeKey === def.key &&
            updateDashboardGaugeNode(previous, slot)) return;
        const gauge = buildDashboardGauge(slot, def.accent);
        if (previous) dashGauges.replaceChild(gauge, previous);
        else dashGauges.appendChild(gauge);
      });
      while (dashGauges.children.length > dashboardGaugeDefs.length) {
        dashGauges.lastElementChild.remove();
      }
      dashGauges.hidden = false;
    }

    function refreshPoolMeasuresView(changedDomain) {
      renderMeasureDomainTabs();
      renderPoolMeasuresGrid(changedDomain);
    }

    // Each dashboard refresh needs a fresh catalog, but simultaneous domains
    // must share that single network read (not four identical requests).
    async function loadDashboardValueCatalog() {
      if (dashboardValueCatalogPromise) return dashboardValueCatalogPromise;
      const promise = (async () => {
        let lastError;
        for (const delay of [0, 250, 600]) {
          if (delay) await waitMs(delay);
          try {
            return await loadDataValueCatalog();
          } catch (err) {
            lastError = err;
          }
        }
        throw lastError;
      })();
      dashboardValueCatalogPromise = promise;
      try {
        return await promise;
      } finally {
        if (dashboardValueCatalogPromise === promise) dashboardValueCatalogPromise = null;
      }
    }

    async function loadPoolMeasureDomain(domainKey, forceRefresh) {
      const cleanDomain = normalizeRuntimeMeasureDomainKey(domainKey);
      if (!cleanDomain) return;
      const state = poolMeasureDomainState[cleanDomain];
      if (!forceRefresh && state.loadPromise) return state.loadPromise;
      const task = (async () => {
        const hadRenderableData = poolMeasureDomainHasRenderableData(cleanDomain, state);
        const requestSeq = state.requestSeq + 1;
        state.requestSeq = requestSeq;
        state.loading = true;
        state.error = '';
        if (hadRenderableData) {
          renderMeasureDomainTabs();
        } else {
          refreshPoolMeasuresView(cleanDomain);
        }

        try {
          await loadDashboardValueCatalog();
          const allEntries = await runtimeMeasureEntriesForDomain(cleanDomain, !!forceRefresh);
          const entries = cleanDomain === 'sondes'
            ? allEntries.filter((entry) => !isPoolDashboardGroupEntry(entry))
            : allEntries;
          const gaugeEntries = cleanDomain === 'sondes'
            ? allEntries.filter((entry) => dashboardGaugeDefs.some((def) => def.key === entry.key))
            : [];
          const ids = entries.map((entry) => Number(entry.id)).filter((id) => Number.isFinite(id));
          // Keep the normal domain query within its existing size limit; the
          // four fixed hero sensors use an independent small runtime request.
          const [values, gaugeValues] = await Promise.all([
            ids.length ? fetchRuntimeValues(ids) : Promise.resolve([]),
            cleanDomain === 'sondes'
              ? fetchRuntimeValues(dashboardGaugeDefs.map((def) => def.id)).catch(() => [])
              : Promise.resolve([])
          ]);
          const sondeSlots = cleanDomain === 'sondes'
            ? enrichPoolSondeSlotsWithRanges(await fetchPoolSondeSlots().catch(() => []), allEntries)
            : [];
          const alarmSlots = cleanDomain === 'alarm'
            ? await fetchPoolAlarmSlots()
            : [];
          if (state.requestSeq !== requestSeq) return;
          state.entries = entries;
          state.gaugeEntries = gaugeEntries;
          state.values = values;
          state.gaugeValues = gaugeValues;
          state.sondeSlots = sondeSlots;
          state.alarmSlots = alarmSlots;
          state.error = '';
          if (cleanDomain === 'alarm' && poolConfigModulesCache) {
            poolConfigRenderHero(poolConfigModulesCache, alarmSlots);
          }
        } catch (err) {
          if (state.requestSeq !== requestSeq) return;
          if (!hadRenderableData) {
            state.entries = [];
            state.gaugeEntries = [];
            state.values = [];
            state.gaugeValues = [];
            state.sondeSlots = [];
            state.alarmSlots = [];
          }
          state.error = 'Chargement ' + formatRuntimeDomainLabel(cleanDomain) + ' echoue: ' + err;
        } finally {
          if (state.requestSeq === requestSeq) {
            state.loading = false;
          }
          refreshPoolMeasuresView(cleanDomain);
        }
      })();
      state.loadPromise = task;
      try {
        return await task;
      } finally {
        if (state.loadPromise === task) state.loadPromise = null;
      }
    }

    async function refreshDashboardMeasureDomains(forceRefresh) {
      if (forceRefresh) invalidatePoolDashboardSlots();
      await Promise.allSettled(
        dashboardMeasureDomainKeys().map((domainKey) => loadPoolMeasureDomain(domainKey, !!forceRefresh))
      );
    }

    async function refreshPoolMeasures(forceRefresh) {
      await Promise.allSettled([
        refreshDashboardMeasureDomains(!!forceRefresh),
        refreshPoolOverview(!!forceRefresh)
      ]);
    }

    function poolConfigDisinfectionLabel(value) {
      const n = Number(value);
      if (n === 0) return tr('pool.disinfection.chlorine.title', 'Chlore / Brome');
      if (n === 1) return tr('pool.disinfection.swg.title', 'Électrolyse');
      if (n === 2) return tr('pool.disinfection.o2.title', 'Oxygène actif');
      if (n === 3) return tr('pool.disinfection.disabled', 'Désactivé');
      return tr('pool.state.unknown', 'Inconnu');
    }

    function poolConfigBoolLabel(value, activeText, inactiveText) {
      return toBool(value) ? (activeText || tr('pool.state.active', 'Actif')) : (inactiveText || tr('pool.state.stopped', 'Arrêt'));
    }

    function poolConfigFormatHour(value) {
      const n = Number(value);
      if (!Number.isFinite(n)) return String(value ?? '-');
      return String(Math.max(0, Math.min(23, Math.trunc(n)))).padStart(2, '0') + ':00';
    }

    function poolConfigHourToMinutes(value) {
      const n = Number(value);
      if (!Number.isFinite(n)) return null;
      return Math.max(0, Math.min(23, Math.trunc(n))) * 60;
    }

    function poolConfigFormatDurationMs(value) {
      const n = Number(value);
      if (!Number.isFinite(n)) return String(value ?? '-');
      if (Math.abs(n) >= 3600000 && n % 3600000 === 0) return String(Math.round(n / 3600000)) + ' h';
      if (Math.abs(n) >= 60000 && n % 60000 === 0) return String(Math.round(n / 60000)) + ' min';
      if (Math.abs(n) >= 1000 && n % 1000 === 0) return String(Math.round(n / 1000)) + ' s';
      return String(Math.round(n)) + ' ms';
    }

    function poolConfigFormatNumber(value) {
      const n = Number(value);
      if (!Number.isFinite(n)) return String(value ?? '-');
      const rounded = Math.round(n * 1000) / 1000;
      const normalized = rounded.toFixed(3).replace(/(?:\.0+|(\.\d*?)0+)$/, '$1');
      return webUiLocale === 'en' ? normalized : normalized.replace('.', ',');
    }

    function poolConfigDoc(moduleName, key) {
      try {
        return configDocFor(moduleName, key, []);
      } catch (err) {
        return null;
      }
    }

    function poolConfigFieldLabel(moduleName, key) {
      const doc = poolConfigDoc(moduleName, key);
      return doc && typeof doc.label === 'string' && doc.label.trim()
        ? doc.label.trim()
        : String(key || '');
    }

    function poolConfigEnumLabel(doc, value) {
      const options = doc && Array.isArray(doc._enumOptions) ? doc._enumOptions : [];
      const current = String(value ?? '');
      for (const opt of options) {
        if (!opt || typeof opt !== 'object') continue;
        if (String(opt.value) === current) {
          return typeof opt.label === 'string' && opt.label.trim() ? opt.label.trim() : current;
        }
      }
      return '';
    }

    function poolConfigFormatValue(moduleName, key, value) {
      if (value === null || typeof value === 'undefined' || value === '') return '-';
      const doc = poolConfigDoc(moduleName, key);
      const enumLabel = poolConfigEnumLabel(doc, value);
      if (enumLabel) return enumLabel;
      if (typeof value === 'boolean') return poolConfigBoolLabel(value);
      const cleanKey = String(key || '').toLowerCase();
      const unit = String(doc && doc.unit ? doc.unit : '').trim();
      if (cleanKey.endsWith('_ms') || unit === 'ms') return poolConfigFormatDurationMs(value);
      if (cleanKey.includes('hour') || /^filtr_(?:start|stop)_/.test(cleanKey)) return poolConfigFormatHour(value);
      if (Number.isFinite(Number(value))) {
        const base = poolConfigFormatNumber(value);
        if (unit === 'C') return base + ' °C';
        if (unit === 'm3') return base + ' m³';
        return unit ? (base + ' ' + unit) : base;
      }
      return String(value);
    }

    function poolConfigAppendMetric(parent, label, value, options) {
      if (!parent) return;
      const opts = options || {};
      const item = document.createElement('div');
      item.className = 'pool-metric' + (opts.featured ? ' is-featured' : '');
      const labelEl = document.createElement('span');
      labelEl.className = 'pool-metric-label';
      labelEl.textContent = String(label || '');
      const valueEl = document.createElement('b');
      valueEl.className = 'pool-metric-value';
      valueEl.textContent = String(value ?? '-');
      item.appendChild(labelEl);
      item.appendChild(valueEl);
      parent.appendChild(item);
    }

    function poolConfigFields(moduleName, data, options) {
      const opts = options || {};
      const keys = Object.keys((data && typeof data === 'object') ? data : {})
        .filter((key) => !opts.exclude || opts.exclude.indexOf(key) < 0)
        .sort();
      const picked = Number.isFinite(Number(opts.limit)) ? keys.slice(0, Number(opts.limit)) : keys;
      return picked.map((key) => ({
        key,
        label: poolConfigFieldLabel(moduleName, key),
        value: poolConfigFormatValue(moduleName, key, data[key])
      }));
    }

    function poolConfigBuildFieldList(moduleName, data, options) {
      const list = document.createElement('div');
      list.className = 'pool-field-list';
      poolConfigFields(moduleName, data, options).forEach((field) => {
        const row = document.createElement('div');
        row.className = 'pool-field-row';
        const label = document.createElement('span');
        label.className = 'pool-field-label';
        label.textContent = field.label;
        const value = document.createElement('b');
        const activeText = tr('pool.state.active', 'Actif').trim().toLowerCase();
        const cleanValue = String(field.value || '').trim().toLowerCase();
        const isActiveValue = cleanValue === activeText || cleanValue === 'active' || cleanValue === 'actif';
        value.className = 'pool-field-value' + (isActiveValue ? ' has-active-dot' : '');
        const valueText = document.createElement('span');
        valueText.textContent = field.value;
        value.appendChild(valueText);
        if (isActiveValue) {
          const dot = document.createElement('span');
          dot.className = 'pool-field-active-dot';
          dot.setAttribute('aria-hidden', 'true');
          value.appendChild(dot);
        }
        row.appendChild(label);
        row.appendChild(value);
        list.appendChild(row);
      });
      if (!list.childNodes.length) {
        const empty = document.createElement('div');
        empty.className = 'pool-field-empty';
        empty.textContent = tr('pool.empty.settings', 'Aucun réglage disponible.');
        list.appendChild(empty);
      }
      return list;
    }

    async function poolConfigFetchModule(moduleName) {
      const cleanModule = nettoyerNomFlowCfg(moduleName);
      const data = await fetchOkJson(
        '/api/flowcfg/module?name=' + encodeURIComponent(cleanModule),
        { cache: 'no-store' },
        tr('pool.error.moduleRead', 'lecture {module} impossible').replace('{module}', cleanModule),
        fetchWithBusyRetry
      );
      return {
        module: cleanModule,
        data: (data && data.data && typeof data.data === 'object') ? data.data : {},
        truncated: !!(data && data.truncated)
      };
    }

    async function poolConfigEnsureDocs() {
      const modules = poolConfigModuleDefs.map((def) => def.module)
        .concat(poolDisinfectionModeDefs.map((def) => def.module));
      await ensureCfgDocsForModule('');
      // Documentation is static for this SPIFFS release; keep the same set of
      // modules but resolve two in parallel rather than eleven serially.
      const workers = Math.min(2, modules.length);
      await Promise.all(Array.from({ length: workers }, async (_, worker) => {
        for (let index = worker; index < modules.length; index += workers) {
          await ensureCfgDocsForModule(modules[index]).catch(() => {});
        }
      }));
    }

    function poolConfigHeroSummary(modules, start, stop) {
      const source = modules && typeof modules === 'object' ? modules : {};
      const modes = source['poollogic/modes'] || {};
      const heater = source['poollogic/heater'] || {};
      const mode = Number(modes.operating_mode);
      const treatment = poolConfigDisinfectionLabel(modes.disinfection_type);
      const heaterState = poolConfigBoolLabel(heater.heater_auto_mode, tr('pool.state.autoShort', 'auto'), tr('pool.state.off', 'arrêt'));
      if (mode === poolOperatingModes.manual) {
        return tr('pool.summary.manual', 'Manu : commandes manuelles, sans filtration ni régulation automatiques. Les protections restent actives.');
      }
      if (mode === poolOperatingModes.winter) {
        return tr('pool.summary.autoWinter', 'Hiver : filtration {start}-{stop} et antigel. Dosages, chauffage, robot et remplissage automatiques suspendus.')
          .replace('{start}', start).replace('{stop}', stop);
      }
      return tr('pool.summary.auto', 'Mode automatique : filtration {start}-{stop}, traitement {treatment}, chauffage {heater}.')
        .replace('{start}', start)
        .replace('{stop}', stop)
        .replace('{treatment}', treatment)
        .replace('{heater}', heaterState);
    }

    function buildDashboardStateBadge(kind) {
      const badge = document.createElement('span');
      badge.className = 'dash-state-badge is-' + kind;
      badge.setAttribute('aria-hidden', 'true');
      badge.innerHTML = kind === 'ok'
        ? '<svg viewBox="0 0 24 24"><path d="M5 12.5l4.5 4.5L19 7"/></svg>'
        : '<svg viewBox="0 0 24 24"><path d="M12 6.5v7.5M12 18h.01"/></svg>';
      return badge;
    }

    function updateDashboardHeaderInfo(modules) {
      if (!appHeaderInfo) return;
      const parts = [];
      const o2 = modules && modules['poollogic/o2'];
      const volume = o2 ? Number(o2.pool_volume_m3) : NaN;
      if (Number.isFinite(volume) && volume > 0) {
        parts.push('Bassin ' + formatDashboardGaugeRange(volume) + ' m³');
      }
      const now = new Date();
      const pad2 = (value) => String(value).padStart(2, '0');
      parts.push(tr('dashboard.header.updated', 'mise à jour à {time}')
        .replace('{time}', pad2(now.getHours()) + ':' + pad2(now.getMinutes())));
      appHeaderInfo.textContent = parts.join(' · ');
    }

    function poolConfigRenderHero(modules, alarmSlots) {
      const modes = modules['poollogic/modes'] || {};
      const filtration = modules['poollogic/filtration'] || {};
      const alarms = poolConfigActiveAlarms(alarmSlots);
      const startValue = filtration.filtr_start_clc ?? filtration.filtr_start_min;
      const stopValue = filtration.filtr_stop_clc ?? filtration.filtr_stop_max;
      const start = poolConfigFormatHour(startValue);
      const stop = poolConfigFormatHour(stopValue);
      if (poolHeroState) {
        const status = alarms.length ? 'alert' : 'ok';
        const wantedBadgeClass = 'dash-state-badge is-' + status;
        poolHeroState.className = 'pool-hero-state ' + (alarms.length ? 'is-alert' : 'is-ok');
        poolHeroState.removeAttribute('aria-busy');
        const badge = poolHeroState.firstElementChild;
        const label = poolHeroState.lastElementChild;
        if (!badge || badge.className !== wantedBadgeClass || !label || label === badge ||
            label.tagName !== 'SPAN') {
          poolHeroState.replaceChildren(buildDashboardStateBadge(status));
          poolHeroState.appendChild(document.createElement('span'));
        }
        const nextLabel = alarms.length
          ? tr('pool.state.alarmNamed', 'Alarme - {alarm}').replace('{alarm}', alarms[0].label)
          : tr('pool.state.normalStatus', 'État normal');
        if (poolHeroState.lastElementChild.textContent !== nextLabel) {
          poolHeroState.lastElementChild.textContent = nextLabel;
        }
      }
      if (poolConfigSummary) {
        poolConfigSummary.classList.remove('is-loading');
        poolConfigSummary.removeAttribute('aria-busy');
        poolConfigSummary.textContent = poolConfigHeroSummary(modules, start, stop);
      }
      updateDashboardHeaderInfo(modules);
      if (dashFilStart) {
        dashFilStart.classList.remove('is-loading');
        dashFilStart.textContent = start;
      }
      if (dashFilStop) {
        dashFilStop.classList.remove('is-loading');
        dashFilStop.textContent = stop;
      }
      renderDashboardFiltrationTimeline(startValue, stopValue);
    }

    function renderDashboardFiltrationTimeline(startValue, stopValue) {
      const startMin = poolConfigHourToMinutes(startValue);
      const stopMin = poolConfigHourToMinutes(stopValue);
      const valid = startMin !== null && stopMin !== null;
      let span = 0;
      if (valid) {
        span = stopMin - startMin;
        if (span <= 0) span += 24 * 60;
      }
      if (dashFilDur) {
        if (valid) {
          const hours = Math.floor(span / 60);
          const minutes = span % 60;
          dashFilDur.textContent = minutes
            ? hours + ' h ' + String(minutes).padStart(2, '0')
            : hours + ' h';
        } else {
          dashFilDur.textContent = '—';
        }
      }
      if (dashFilWindow) {
        if (valid) {
          dashFilWindow.style.left = (startMin / 1440 * 100).toFixed(2) + '%';
          dashFilWindow.style.width = Math.min(100, span / 1440 * 100).toFixed(2) + '%';
        } else {
          dashFilWindow.style.left = '0%';
          dashFilWindow.style.width = '0%';
        }
      }
      if (dashFilNow) {
        const now = new Date();
        dashFilNow.style.left = ((now.getHours() * 60 + now.getMinutes()) / 1440 * 100).toFixed(2) + '%';
      }
    }

    async function refreshPoolOverview(forceRefresh) {
      if (forceRefresh) invalidatePoolDashboardSlots();

      const results = await Promise.allSettled([
        poolConfigFetchModule('poollogic/modes'),
        fetchPoolAlarmSlots()
      ]);
      const modesResult = results[0];
      const alarmsResult = results[1];

      if (modesResult.status === 'fulfilled') {
        const payload = modesResult.value;
        poolConfigModulesCache = Object.assign({}, poolConfigModulesCache || {}, {
          [payload.module]: payload.data
        });
      }

      if (poolConfigModulesCache && alarmsResult.status === 'fulfilled') {
        poolConfigRenderHero(poolConfigModulesCache, alarmsResult.value);
      }
    }

    function poolConfigRenderDisinfection(modules) {
      if (!poolDisinfectionModes) return;
      poolDisinfectionModes.hidden = false;
      poolDisinfectionModes.innerHTML = '';
      const modes = modules['poollogic/modes'] || {};
      const selectedType = Number(modes.disinfection_type);
      const selectedDef = poolDisinfectionModeDefs.find((def) => selectedType === def.typeValue) || poolDisinfectionModeDefs[0];
      const selected = selectedType === selectedDef.typeValue;
      const data = selected ? (modules[selectedDef.module] || {}) : {};

      const selector = document.createElement('div');
      selector.className = 'pool-treatment-selector';
      const selectorHead = document.createElement('div');
      selectorHead.className = 'pool-card-head pool-treatment-title';
      const selectorIcon = document.createElement('span');
      selectorIcon.className = 'ui-msr pool-card-icon pool-treatment-title-icon';
      selectorIcon.setAttribute('aria-hidden', 'true');
      selectorIcon.textContent = 'water_drop';
      const selectorTitleWrap = document.createElement('div');
      selectorTitleWrap.className = 'pool-card-title-wrap';
      const selectorTitle = document.createElement('h3');
      selectorTitle.textContent = tr('pool.treatment.title', 'Traitement de l’eau');
      selectorTitleWrap.appendChild(selectorTitle);
      selectorHead.appendChild(selectorIcon);
      selectorHead.appendChild(selectorTitleWrap);
      selector.appendChild(selectorHead);

      const choiceGroup = document.createElement('div');
      choiceGroup.className = 'pool-treatment-choice-group';
      poolDisinfectionModeDefs.forEach((def) => {
        const choice = document.createElement('button');
        choice.type = 'button';
        choice.disabled = true;
        choice.className = 'pool-treatment-choice' + (selectedType === def.typeValue ? ' is-selected' : '');
        const choiceIcon = document.createElement('span');
        choiceIcon.className = 'ui-msr pool-treatment-choice-icon';
        choiceIcon.setAttribute('aria-hidden', 'true');
        choiceIcon.textContent = def.icon;
        const choiceLabel = document.createElement('span');
        choiceLabel.textContent = tr(def.titleKey, def.title);
        choice.appendChild(choiceIcon);
        choice.appendChild(choiceLabel);
        choiceGroup.appendChild(choice);
      });
      selector.appendChild(choiceGroup);

      const detail = document.createElement('article');
      detail.className = 'pool-treatment-detail is-' + selectedDef.accent;
      const head = document.createElement('div');
      head.className = 'pool-card-head';
      const icon = document.createElement('span');
      icon.className = 'ui-msr pool-card-icon';
      icon.setAttribute('aria-hidden', 'true');
      icon.textContent = selectedDef.icon;
      const copy = document.createElement('div');
      copy.className = 'pool-card-title-wrap';
      const title = document.createElement('h3');
      title.textContent = selected ? tr(selectedDef.titleKey, selectedDef.title) : poolConfigDisinfectionLabel(selectedType);
      const note = document.createElement('p');
      note.textContent = selected
        ? tr(selectedDef.noteKey, selectedDef.note)
        : tr('pool.disinfection.disabled.note', 'Aucun traitement de désinfection n’est sélectionné.');
      copy.appendChild(title);
      copy.appendChild(note);
      head.appendChild(icon);
      head.appendChild(copy);
      detail.appendChild(head);

      const metrics = document.createElement('div');
      metrics.className = 'pool-metric-grid';
      if (selected) {
        if (selectedDef.key === 'chlorine') {
          poolConfigAppendMetric(metrics, tr('pool.metric.setpoint', 'Consigne'), poolConfigFormatValue(selectedDef.module, 'dis_setpoint', data.dis_setpoint), { featured: true });
          poolConfigAppendMetric(metrics, tr('pool.metric.window', 'Fenêtre'), poolConfigFormatValue(selectedDef.module, 'dis_window_ms', data.dis_window_ms));
        } else if (selectedDef.key === 'swg') {
          poolConfigAppendMetric(metrics, tr('pool.metric.control', 'Contrôle'), poolConfigFormatValue(selectedDef.module, 'swg_control_mode', data.swg_control_mode), { featured: true });
          poolConfigAppendMetric(metrics, tr('pool.metric.delay', 'Délai'), poolConfigFormatValue(selectedDef.module, 'dly_electro_min', data.dly_electro_min));
          poolConfigAppendMetric(metrics, tr('pool.metric.waterSafety', 'Sécurité eau'), poolConfigFormatValue(selectedDef.module, 'secure_elec_t', data.secure_elec_t));
        } else if (selectedDef.key === 'o2') {
          poolConfigAppendMetric(metrics, tr('pool.metric.poolVolume', 'Volume bassin'), poolConfigFormatValue(selectedDef.module, 'pool_volume_m3', data.pool_volume_m3), { featured: true });
          poolConfigAppendMetric(metrics, tr('pool.metric.weeklyDose', 'Dose hebdo'), poolConfigFormatValue(selectedDef.module, 'dose_ml_10m3_week', data.dose_ml_10m3_week));
          poolConfigAppendMetric(metrics, tr('pool.metric.injections', 'Injections'), poolConfigFormatValue(selectedDef.module, 'split_count', data.split_count));
          poolConfigAppendMetric(metrics, tr('pool.metric.pending', 'En attente'), poolConfigFormatValue(selectedDef.module, 'pending_ml', data.pending_ml));
        }
      }
      detail.appendChild(metrics);

      poolDisinfectionModes.appendChild(selector);
      poolDisinfectionModes.appendChild(detail);
    }

    function poolConfigActiveAlarms(alarmSlots) {
      return (Array.isArray(alarmSlots) ? alarmSlots : [])
        .filter((slot) => {
          if (!slot || slot.enabled === false) return false;
          return slot.conditionTrue === true || slot.latched === true;
        })
        .map((slot) => {
          const label = String(slot.label || '').trim() || tr('pool.alarm.defaultLabel', 'Alarme piscine');
          return { label };
        });
    }

    function poolConfigRenderFiltrationCard(def, data) {
      const card = document.createElement('article');
      card.className = 'pool-config-card pool-filtration-card';

      const head = document.createElement('div');
      head.className = 'pool-card-head';
      const icon = document.createElement('span');
      icon.className = 'ui-msr pool-card-icon';
      icon.setAttribute('aria-hidden', 'true');
      icon.textContent = def.icon;
      const copy = document.createElement('div');
      copy.className = 'pool-card-title-wrap';
      const title = document.createElement('h3');
      title.textContent = tr(def.titleKey, def.title);
      copy.appendChild(title);
      head.appendChild(icon);
      head.appendChild(copy);
      card.appendChild(head);

      const start = poolConfigFormatHour(data.filtr_start_clc ?? data.filtr_start_min);
      const stop = poolConfigFormatHour(data.filtr_stop_clc ?? data.filtr_stop_max);
      const times = document.createElement('div');
      times.className = 'pool-filtration-times';
      const startEl = document.createElement('b');
      startEl.textContent = start;
      const arrow = document.createElement('span');
      arrow.className = 'ui-msr pool-filtration-arrow';
      arrow.setAttribute('aria-hidden', 'true');
      arrow.textContent = 'arrow_forward';
      const stopEl = document.createElement('b');
      stopEl.textContent = stop;
      times.appendChild(startEl);
      times.appendChild(arrow);
      times.appendChild(stopEl);
      card.appendChild(times);
      return card;
    }

    function poolConfigRenderGeneralCards(modules) {
      if (!poolConfigGrid) return;
      poolConfigGrid.innerHTML = '';
      const order = ['poollogic/heater', 'poollogic/safety', 'poollogic/regulation', 'poollogic/robot'];
      const orderedDefs = poolConfigModuleDefs.slice().sort((a, b) => {
        const ai = order.indexOf(a.module);
        const bi = order.indexOf(b.module);
        return (ai < 0 ? 999 : ai) - (bi < 0 ? 999 : bi);
      });
      orderedDefs.forEach((def) => {
        if (def.module === 'poollogic/modes' || def.module === 'poollogic/filtration' || def.module === 'poollogic/refill') return;
        const data = modules[def.module] || {};
        if (def.module === 'poollogic/filtration') {
          poolConfigGrid.appendChild(poolConfigRenderFiltrationCard(def, data));
          return;
        }
        const card = document.createElement('article');
        card.className = 'pool-config-card pool-config-card-' + runtimeMeasureCssSlug(def.module);

        const head = document.createElement('div');
        head.className = 'pool-card-head';
        const icon = document.createElement('span');
        icon.className = 'ui-msr pool-card-icon';
        icon.setAttribute('aria-hidden', 'true');
        icon.textContent = def.icon;
        const copy = document.createElement('div');
        copy.className = 'pool-card-title-wrap';
        const title = document.createElement('h3');
        title.textContent = tr(def.titleKey, def.title);
        const note = document.createElement('p');
        note.textContent = tr(def.noteKey, def.note);
        copy.appendChild(title);
        copy.appendChild(note);
        head.appendChild(icon);
        head.appendChild(copy);
        card.appendChild(head);
        card.appendChild(poolConfigBuildFieldList(def.module, data));
        poolConfigGrid.appendChild(card);
      });
    }

    function poolConfigRender(modules, alarmSlots) {
      const source = modules && typeof modules === 'object' ? modules : {};
      poolConfigRenderHero(source, alarmSlots);
      renderDashboardDisinfection(source);
      poolConfigRenderDisinfection(source);
      poolConfigRenderGeneralCards(source);
    }

    function renderDashboardDisinfection(modules) {
      if (!dashDisinfection) return;
      const source = modules && typeof modules === 'object' ? modules : {};
      const modes = source['poollogic/modes'] || {};
      const selectedType = Number(modes.disinfection_type);
      const selectedDef = poolDisinfectionModeDefs.find((def) => selectedType === def.typeValue) || null;
      const selected = !!selectedDef;
      const data = selected ? (source[selectedDef.module] || {}) : {};

      dashDisinfection.innerHTML = '';
      const card = document.createElement('article');
      card.className = 'dash-disinfection';

      const head = document.createElement('div');
      head.className = 'dash-disinfection-head';
      const icon = document.createElement('span');
      icon.className = 'dash-disinfection-icon';
      icon.setAttribute('aria-hidden', 'true');
      const disinfectionIconKind = { science: 'flask', bolt: 'bolt', bubble_chart: 'drop' };
      icon.appendChild(buildRuntimeActionIcon(selected ? (disinfectionIconKind[selectedDef.icon] || 'flask') : 'equipment'));
      const copy = document.createElement('div');
      copy.className = 'dash-disinfection-copy';
      const title = document.createElement('h3');
      title.textContent = selected ? tr(selectedDef.titleKey, selectedDef.title) : tr('pool.disinfection.disabled', 'Désactivé');
      const note = document.createElement('p');
      note.textContent = selected
        ? tr(selectedDef.noteKey, selectedDef.note)
        : tr('pool.disinfection.disabled.note', 'Aucun traitement de désinfection n’est sélectionné.');
      copy.appendChild(title);
      copy.appendChild(note);
      head.appendChild(icon);
      head.appendChild(copy);
      card.appendChild(head);

      if (selected) {
        const metrics = document.createElement('div');
        metrics.className = 'dash-disinfection-metrics';
        if (selectedDef.key === 'chlorine') {
          poolConfigAppendMetric(metrics, tr('pool.metric.setpoint', 'Consigne'), poolConfigFormatValue(selectedDef.module, 'dis_setpoint', data.dis_setpoint), { featured: true });
          poolConfigAppendMetric(metrics, tr('pool.metric.window', 'Fenêtre'), poolConfigFormatValue(selectedDef.module, 'dis_window_ms', data.dis_window_ms));
        } else if (selectedDef.key === 'swg') {
          poolConfigAppendMetric(metrics, tr('pool.metric.control', 'Contrôle'), poolConfigFormatValue(selectedDef.module, 'swg_control_mode', data.swg_control_mode), { featured: true });
          poolConfigAppendMetric(metrics, tr('pool.metric.delay', 'Délai'), poolConfigFormatValue(selectedDef.module, 'dly_electro_min', data.dly_electro_min));
          poolConfigAppendMetric(metrics, tr('pool.metric.waterSafety', 'Sécurité eau'), poolConfigFormatValue(selectedDef.module, 'secure_elec_t', data.secure_elec_t));
        } else if (selectedDef.key === 'o2') {
          poolConfigAppendMetric(metrics, tr('pool.metric.poolVolume', 'Volume bassin'), poolConfigFormatValue(selectedDef.module, 'pool_volume_m3', data.pool_volume_m3), { featured: true });
          poolConfigAppendMetric(metrics, tr('pool.metric.weeklyDose', 'Dose hebdo'), poolConfigFormatValue(selectedDef.module, 'dose_ml_10m3_week', data.dose_ml_10m3_week));
          poolConfigAppendMetric(metrics, tr('pool.metric.injections', 'Injections'), poolConfigFormatValue(selectedDef.module, 'split_count', data.split_count));
          poolConfigAppendMetric(metrics, tr('pool.metric.pending', 'En attente'), poolConfigFormatValue(selectedDef.module, 'pending_ml', data.pending_ml));
        }
        card.appendChild(metrics);
      }
      dashDisinfection.appendChild(card);
    }

    function poolConfigRenderSkeleton() {
      if (poolHeroState) {
        poolHeroState.innerHTML = '';
        poolHeroState.className = 'pool-hero-state is-loading';
        poolHeroState.setAttribute('aria-busy', 'true');
      }
      if (poolConfigSummary) {
        poolConfigSummary.textContent = '';
        poolConfigSummary.classList.add('is-loading');
        poolConfigSummary.setAttribute('aria-busy', 'true');
      }
      if (dashFilStart) {
        dashFilStart.textContent = '--:--';
        dashFilStart.classList.add('is-loading');
      }
      if (dashFilStop) {
        dashFilStop.textContent = '--:--';
        dashFilStop.classList.add('is-loading');
      }
      if (dashFilDur) dashFilDur.textContent = '—';
      if (dashFilWindow) {
        dashFilWindow.style.left = '0%';
        dashFilWindow.style.width = '0%';
      }
      if (dashFilNow) dashFilNow.style.left = '0%';
      if (poolDisinfectionModes) {
        poolDisinfectionModes.hidden = false;
        poolDisinfectionModes.innerHTML = '';
        for (let i = 0; i < 2; i += 1) {
          const card = document.createElement('article');
          card.className = (i === 0 ? 'pool-treatment-selector' : 'pool-treatment-detail') + ' pool-config-skeleton';
          card.appendChild(createSkeletonLine('', 58));
          card.appendChild(createSkeletonLine('', 86));
          card.appendChild(createSkeletonLine('', 42));
          poolDisinfectionModes.appendChild(card);
        }
      }
      if (poolConfigGrid) {
        poolConfigGrid.innerHTML = '';
        for (let i = 0; i < 4; i += 1) {
          const card = document.createElement('article');
          card.className = 'pool-config-card pool-config-skeleton';
          card.appendChild(createSkeletonLine('', i % 2 === 0 ? 52 : 66));
          card.appendChild(createSkeletonLine('', 88));
          card.appendChild(createSkeletonLine('', 74));
          poolConfigGrid.appendChild(card);
        }
      }
    }

    function poolConfigRenderError(err) {
      const detailText = String(err || tr('pool.error.readFailed', 'Lecture de la configuration impossible.'));
      if (poolHeroState) {
        poolHeroState.className = 'pool-hero-state is-alert';
        poolHeroState.removeAttribute('aria-busy');
        poolHeroState.innerHTML = '';
        poolHeroState.appendChild(buildDashboardStateBadge('error'));
        const label = document.createElement('span');
        label.textContent = tr('pool.state.unavailable', 'État indisponible');
        poolHeroState.appendChild(label);
      }
      if (poolConfigSummary) {
        poolConfigSummary.classList.remove('is-loading');
        poolConfigSummary.removeAttribute('aria-busy');
        poolConfigSummary.textContent = detailText;
      }
      [dashFilStart, dashFilStop].forEach((node) => {
        if (!node) return;
        node.classList.remove('is-loading');
        node.textContent = '--:--';
      });
      if (dashFilWindow) {
        dashFilWindow.style.left = '0%';
        dashFilWindow.style.width = '0%';
      }
      if (poolDisinfectionModes) {
        poolDisinfectionModes.innerHTML = '';
        poolDisinfectionModes.hidden = true;
      }
      if (!poolConfigGrid) return;
      poolConfigGrid.innerHTML = '';
      const card = document.createElement('article');
      card.className = 'pool-config-card pool-config-error-card';
      const head = document.createElement('div');
      head.className = 'pool-card-head';
      const icon = document.createElement('span');
      icon.className = 'ui-msr pool-card-icon';
      icon.setAttribute('aria-hidden', 'true');
      icon.textContent = 'error';
      const copy = document.createElement('div');
      copy.className = 'pool-card-title-wrap';
      const title = document.createElement('h3');
      title.textContent = tr('pool.error.title', 'Configuration piscine indisponible');
      const detail = document.createElement('p');
      detail.textContent = detailText;
      copy.appendChild(title);
      copy.appendChild(detail);
      head.appendChild(icon);
      head.appendChild(copy);
      card.appendChild(head);
      poolConfigGrid.appendChild(card);
    }

    // Reads every module the pool cards need: one /api/flowcfg/bundle request,
    // or, if that fails (firmware without the route, answer too large), one
    // request per module with at most two at a time so the ESP32 is not flooded.
    async function poolConfigFetchModules(moduleNames, isCurrent) {
      const names = moduleNames.map((name) => nettoyerNomFlowCfg(name));
      try {
        const bundle = await fetchOkJson(
          '/api/flowcfg/bundle?names=' + encodeURIComponent(names.join(',')),
          { cache: 'no-store' },
          tr('pool.error.moduleRead', 'lecture {module} impossible').replace('{module}', names.join(', ')),
          fetchWithBusyRetry
        );
        const found = bundle && bundle.modules && typeof bundle.modules === 'object' ? bundle.modules : null;
        if (found && names.every((name) => found[name] && typeof found[name] === 'object')) {
          return Object.fromEntries(names.map((name) => [name, found[name]]));
        }
      } catch (err) {
      }
      const modules = {};
      const workers = Math.min(2, names.length);
      await Promise.all(Array.from({ length: workers }, async (_, worker) => {
        for (let index = worker; index < names.length; index += workers) {
          if (!isCurrent()) return;
          const payload = await poolConfigFetchModule(names[index]);
          modules[payload.module] = payload.data;
        }
      }));
      return modules;
    }

    async function loadPoolConfig(forceRefresh) {
      const reqSeq = ++poolConfigReqSeq;
      const isCurrent = () => reqSeq === poolConfigReqSeq;
      if (!poolConfigLoadedOnce || forceRefresh) poolConfigRenderSkeleton();
      if (forceRefresh) invalidatePoolDashboardSlots();
      try {
        const allDefs = poolConfigModuleDefs.concat(poolDisinfectionModeDefs);
        // The field documentation, the values and the alarm slots do not
        // depend on each other: request them together.
        const [, modules, alarmSlots] = await Promise.all([
          poolConfigEnsureDocs().catch(() => {}),
          poolConfigFetchModules(allDefs.map((def) => def.module), isCurrent),
          fetchPoolAlarmSlots()
        ]);
        if (!isCurrent()) return;
        poolConfigModulesCache = modules;
        poolConfigRender(modules, alarmSlots);
        poolConfigLoadedOnce = true;
      } catch (err) {
        if (!isCurrent()) return;
        poolConfigRenderError(err);
      }
    }

    function stopPoolAiPreviewPolling() {
      if (!poolAiPreviewPollTimer) return;
      clearTimeout(poolAiPreviewPollTimer);
      poolAiPreviewPollTimer = null;
    }

    function formatPoolAiInsightTimestamp(rawEpochSeconds) {
      const epochSeconds = Number(rawEpochSeconds);
      if (!Number.isFinite(epochSeconds) || epochSeconds <= 0) return '';
      const generatedAt = new Date(Math.trunc(epochSeconds) * 1000);
      if (!Number.isFinite(generatedAt.getTime())) return '';
      const pad2 = (value) => String(value).padStart(2, '0');
      return pad2(generatedAt.getDate()) + '/' +
        pad2(generatedAt.getMonth() + 1) + ' ' +
        pad2(generatedAt.getHours()) + ':' +
        pad2(generatedAt.getMinutes());
    }

    function refreshPoolAiResultTitle() {
      if (!poolAiResultTitle) return;
      const generatedAt = String(poolAiResultTitle.dataset.generatedAt || '');
      poolAiResultTitle.textContent = generatedAt
        ? tr('pool.ai.resultAt', 'Préconisation et explication au {date}').replace('{date}', generatedAt)
        : tr('pool.ai.result', 'Préconisation et explication');
    }

    function syncPoolAiRefreshButton(busy) {
      if (!poolAiRefreshBtn) return;
      poolAiRefreshBtn.disabled = !!busy || !poolAiReady;
    }

    function renderPoolAiPreview(payload) {
      const insightText = String(payload && payload.insight_text ? payload.insight_text : '');
      if (poolAiInsightText) {
        poolAiInsightText.textContent = insightText || '—';
      }
      if (poolAiResultTitle) {
        const generatedAt = insightText
          ? formatPoolAiInsightTimestamp(payload && payload.insight_generated_at_utc)
          : '';
        poolAiResultTitle.dataset.generatedAt = generatedAt;
        refreshPoolAiResultTitle();
      }
      const enabled = !!(payload && payload.enabled === true);
      const apiKeyConfigured = !!(payload && payload.api_key_configured === true);
      poolAiReady = enabled && apiKeyConfigured;
      syncPoolAiRefreshButton(false);
      if (!poolAiStatus) return;

      poolAiStatus.classList.remove('is-ready', 'is-error');
      const insightState = String(payload && payload.insight_state ? payload.insight_state : 'idle');
      if (insightState === 'queued' || insightState === 'loading') {
        poolAiStatus.textContent = tr('pool.ai.analysisPending', 'Analyse IA en cours…');
        return;
      }
      if (insightState === 'failed') {
        const detail = String(payload && payload.insight_message ? payload.insight_message : '').trim();
        poolAiStatus.textContent = detail
          ? tr('pool.ai.analysisError', 'Échec de l’analyse IA.') + ' ' + detail
          : tr('pool.ai.analysisError', 'Échec de l’analyse IA.');
        poolAiStatus.classList.add('is-error');
        return;
      }
      if (poolAiReady) {
        poolAiStatus.textContent = tr('pool.ai.agentReady', 'Agent prêt');
        poolAiStatus.classList.add('is-ready');
        return;
      }
      poolAiStatus.textContent = enabled
        ? tr('pool.ai.agentMissingKey', 'Clé API OpenAI non configurée.')
        : tr('pool.ai.agentDisabled', 'Fonction IA désactivée.');
    }

    async function loadPoolAiPreview(refreshWeather, pollAttempt) {
      const attempt = Math.max(0, Number(pollAttempt) || 0);
      const reqSeq = ++poolAiPreviewReqSeq;
      stopPoolAiPreviewPolling();
      syncPoolAiRefreshButton(true);
      if (poolAiStatus && (refreshWeather || !poolAiPreviewLoadedOnce)) {
        poolAiStatus.textContent = tr('pool.ai.loading', 'Chargement de l’analyse…');
        poolAiStatus.classList.remove('is-ready', 'is-error');
      }
      try {
        const endpoint = '/api/ai/pool-preview' + (refreshWeather ? '?refresh=1' : '');
        const payload = await fetchOkJson(endpoint,
                                          { cache: 'no-store' },
                                          tr('pool.ai.error', 'Analyse IA indisponible.'));
        if (reqSeq !== poolAiPreviewReqSeq) return;
        renderPoolAiPreview(payload);
        poolAiPreviewLoadedOnce = true;

        const weatherState = String(payload.weather_state || 'idle');
        const insightState = String(payload.insight_state || 'idle');
        const pending = weatherState === 'queued' || weatherState === 'loading' ||
          insightState === 'queued' || insightState === 'loading';
        if (pending && attempt < 90 && getActivePageId() === 'page-dashboard') {
          poolAiPreviewPollTimer = setTimeout(() => {
            poolAiPreviewPollTimer = null;
            runAsyncTaskSafely(() => loadPoolAiPreview(false, attempt + 1));
          }, 1000);
        }
      } catch (err) {
        if (reqSeq !== poolAiPreviewReqSeq) return;
        if (poolAiStatus) {
          poolAiStatus.textContent = String(err && err.message ? err.message : tr('pool.ai.error', 'Analyse IA indisponible.'));
          poolAiStatus.classList.remove('is-ready');
          poolAiStatus.classList.add('is-error');
        }
      } finally {
        if (reqSeq === poolAiPreviewReqSeq) {
          syncPoolAiRefreshButton(false);
        }
      }
    }

    async function requestPoolAiInsight() {
      stopPoolAiPreviewPolling();
      syncPoolAiRefreshButton(true);
      if (poolAiStatus) {
        poolAiStatus.textContent = tr('pool.ai.analysisPending', 'Analyse IA en cours…');
        poolAiStatus.classList.remove('is-ready', 'is-error');
      }
      try {
        const requestResult = await fetchOkJson('/api/ai/pool-insight',
                                                { method: 'POST', cache: 'no-store' },
                                                tr('pool.ai.analysisError', 'Échec de l’analyse IA.'));
        await loadPoolAiPreview(false, 0);
        if (requestResult && requestResult.reused === true && poolAiStatus) {
          poolAiStatus.textContent = tr('pool.ai.cached', 'Analyse existante réutilisée (moins d’une heure).');
          poolAiStatus.classList.remove('is-error');
          poolAiStatus.classList.add('is-ready');
        }
      } catch (err) {
        if (poolAiStatus) {
          poolAiStatus.textContent = String(err && err.message
            ? err.message
            : tr('pool.ai.analysisError', 'Échec de l’analyse IA.'));
          poolAiStatus.classList.remove('is-ready');
          poolAiStatus.classList.add('is-error');
        }
      } finally {
        syncPoolAiRefreshButton(false);
      }
    }

    async function onDashboardPageShown(forceRefresh) {
      refreshPoolMeasuresView();
      startPoolMeasuresTimer();
      const visitToken = pageLoadToken;
      const measureTask = refreshDashboardMeasureDomains(!!forceRefresh);
      const configTask = loadPoolConfig(!!forceRefresh || !poolConfigLoadedOnce);
      await Promise.allSettled([measureTask, configTask]);
      if (visitToken === pageLoadToken && getActivePageId() === 'page-dashboard') {
        await loadPoolAiPreview(false, 0);
      }
    }

    // Only check automatically when opening the Updates page, and only if
    // an HTTP release host is actually configured. Never start a manifest
    // check while a Flow.io, Remote Display or Nextion OTA is in progress.
    // All status reads below are local to the Waveshare ESP32-S3: there is
    // no extra traffic to the remote ESP32 during its firmware/TFT transfer.
    function upgradeAutoCheckIsIdle(status) {
      if (!status || status.ok !== true || status.busy !== false ||
          status.pending === true ||
          !['idle', 'done', 'error'].includes(String(status.state || ''))) {
        return false;
      }
      const session = readUpgradeUiSession();
      if (session && (session.awaitingReconnect ||
          !['idle', 'done', 'error'].includes(String(session.phase || 'idle')))) {
        return false;
      }
      if (remoteOtaMonitor && !remoteOtaMonitor.finished) return false;
      return !upgradeCheckPromise;
    }

    async function autoCheckFirmwareUpdatesOnPageOpen(status, visitId) {
      const stillOnPage = () => visitId === upgradePageVisitId &&
        !document.hidden && getActivePageId() === 'page-system';
      if (!stillOnPage() || !upgradeAutoCheckIsIdle(status)) return;
      try {
        // The user can leave update_host empty to disable all automatic
        // checks. update_path may legitimately be empty (server root).
        const config = await fetchOkJson('/api/fwupdate/config',
          { cache: 'no-store' }, 'configuration OTA indisponible');
        const host = String(config && config.update_host || '').trim();
        if (!config || config.ok !== true || !host ||
            /^https?:\/\/$/i.test(host) || !stillOnPage()) return;

        // Both workers have lightweight status snapshots on Flow.io itself.
        // Do not probe/poll the Remote Display across the network.
        const workers = await Promise.all([
          fetchOkJson('/api/upgrade/remote-legacy/status', { cache: 'no-store' },
            'état OTA Remote Display indisponible'),
          fetchOkJson('/api/upgrade/remote-nextion/status', { cache: 'no-store' },
            'état OTA Nextion distant indisponible')
        ]);
        if (!stillOnPage() || workers.some((worker) => {
          const phase = String(worker && (worker.stage || worker.phase) || '');
          return !worker || worker.ok !== true ||
            !['idle', 'done', 'error'].includes(phase);
        })) return;

        // A firmware OTA may have started while config was being read.
        // Confirm admission a final time before the existing POST /check.
        const latest = await fetchOkJson('/api/fwupdate/status',
          { cache: 'no-store' }, 'état OTA indisponible');
        if (stillOnPage() && upgradeAutoCheckIsIdle(latest)) {
          await checkFirmwareUpdates(); // exactly the same flow as manual click
        }
      } catch (_) {
        // This is optional on-entry work: keep any existing catalog and
        // the manual "Vérifier les mises à jour" action usable.
      }
    }

    async function onUpgradePageShown() {
      const visitId = ++upgradePageVisitId;
      renderUpgradeJourney(readUpgradeUiSession() || { phase: 'idle', target: '', detail: tr('updates.none', 'Aucune opération en cours.') });
      renderUpgradeCatalog();
      resumeUpgradeReconnectFlow();
      await loadWebMeta().catch(() => {});
      const status = await refreshUpgradeStatus();
      startUpgradeStatusPolling();
      await autoCheckFirmwareUpdatesOnPageOpen(status, visitId);
    }

    function calibrationNormalizeSensorKey(rawKey) {
      const key = String(rawKey || '').trim();
      if (Object.prototype.hasOwnProperty.call(calibrationSensorDefs, key)) return key;
      return 'ph';
    }

    function calibrationSensorDef(sensorKey) {
      return calibrationSensorDefs[calibrationNormalizeSensorKey(sensorKey)];
    }

    function calibrationCurrentSensorDef() {
      const selected = calibrationSensorSelect ? calibrationSensorSelect.value : 'ph';
      return calibrationSensorDef(selected);
    }

    function calibrationParseNumberLoose(rawValue) {
      if (rawValue === null || typeof rawValue === 'undefined') return NaN;
      const normalized = String(rawValue).trim().replace(',', '.');
      if (!normalized) return NaN;
      const value = Number(normalized);
      return Number.isFinite(value) ? value : NaN;
    }

    function calibrationReadInputNumber(inputEl, label) {
      const value = calibrationParseNumberLoose(inputEl ? inputEl.value : '');
      if (!Number.isFinite(value)) {
        throw new Error(label + ' invalide');
      }
      return value;
    }

    function calibrationFormatNumber(value, maxDecimals) {
      const n = Number(value);
      if (!Number.isFinite(n)) return '-';
      const decimals = Math.max(0, Math.min(8, Number(maxDecimals)));
      const fixed = n.toFixed(Number.isFinite(decimals) ? decimals : 4);
      const trimmed = fixed.replace(/(\.\d*?[1-9])0+$/g, '$1').replace(/\.0+$/g, '');
      return trimmed.replace('.', ',');
    }

    function calibrationPatchNumber(value) {
      const n = Number(value);
      if (!Number.isFinite(n)) throw new Error(tr('calibration.err.invalidCoefficient', 'coefficient invalide'));
      return Number(n.toFixed(9));
    }

    function calibrationSetStatus(message, tone) {
      const text = String(message || '').trim() || tr('calibration.ready', 'Étalonnage prêt.');
      if (calibrationStatus) {
        calibrationStatus.textContent = text;
        calibrationStatus.classList.remove('is-ok', 'is-error', 'is-busy');
        if (tone === 'ok') calibrationStatus.classList.add('is-ok');
        else if (tone === 'error') calibrationStatus.classList.add('is-error');
        else if (tone === 'busy') calibrationStatus.classList.add('is-busy');
      }
      if (calibrationStatusChip) {
        if (tone === 'busy') {
          calibrationStatusChip.textContent = tr('calibration.chip.loading', 'Chargement');
        } else if (tone === 'error') {
          calibrationStatusChip.textContent = tr('calibration.chip.error', 'Erreur');
        } else if (tone === 'ok') {
          calibrationStatusChip.textContent = tr('calibration.chip.ok', 'OK');
        } else {
          calibrationStatusChip.textContent = tr('calibration.chip.ready', 'Prêt');
        }
      }
    }

    function calibrationSetSummary(moduleName, c0, c1) {
      if (calibrationIoModule) {
        calibrationIoModule.textContent = moduleName && String(moduleName).trim() ? String(moduleName).trim() : '-';
      }
      if (calibrationC0Current) {
        calibrationC0Current.textContent = Number.isFinite(c0) ? calibrationFormatNumber(c0, 6) : '-';
      }
      if (calibrationC1Current) {
        calibrationC1Current.textContent = Number.isFinite(c1) ? calibrationFormatNumber(c1, 6) : '-';
      }
    }

    function calibrationSetModeUi(mode) {
      const twoPoint = mode === 'two';
      if (calibrationTwoPointFields) calibrationTwoPointFields.hidden = !twoPoint;
      if (calibrationOnePointFields) calibrationOnePointFields.hidden = twoPoint;
      if (calibrationModeHint) {
        calibrationModeHint.textContent = twoPoint
          ? tr('calibration.mode.two.hint', 'Mode 2 points actif: recalcul de C0 et C1.')
          : tr('calibration.mode.one.hint', 'Mode 1 point actif: C0 conservé, ajustement de C1 (offset).');
      }
    }

    function calibrationResetComputedUi() {
      calibrationComputed = null;
      if (calibrationPreview) {
        calibrationPreview.hidden = true;
        calibrationPreview.innerHTML = '';
      }
      if (calibrationChecks) {
        calibrationChecks.hidden = true;
        calibrationChecks.innerHTML = '';
      }
      if (calibrationApplyBtn) calibrationApplyBtn.disabled = true;
    }

    function calibrationIoModuleFromId(ioIdRaw) {
      const ioId = Number(ioIdRaw);
      if (!Number.isFinite(ioId)) return '';
      const idx = Math.round(ioId) - 192;
      if (idx >= 0 && idx <= 15) {
        return 'io/input/a' + String(idx).padStart(2, '0');
      }
      return '';
    }

    function calibrationIoIdFromAnalogSlot(slotRaw) {
      const slot = Number(slotRaw);
      if (!Number.isFinite(slot)) return NaN;
      const idx = Math.trunc(slot);
      if (idx < 0 || idx > 15) return NaN;
      return 192 + idx;
    }

    async function calibrationEnsureDocSourcesLoaded() {
      if (cfgDocSources.length > 0) return;
      if (!flowCfgDocsLoaded) {
        await chargerFlowCfgDocs();
        return;
      }
      await ensureCfgDocsForModule('');
    }

    async function calibrationFetchFlowModule(moduleName) {
      const cleanModule = nettoyerNomFlowCfg(moduleName);
      if (!cleanModule) throw new Error(tr('calibration.err.invalidModule', 'module invalide'));
      const data = await fetchOkJson(
        '/api/flowcfg/module?name=' + encodeURIComponent(cleanModule),
        { cache: 'no-store' },
        'lecture module ' + cleanModule + ' impossible',
        fetchWithBusyRetry
      );
      if (!data || typeof data.data !== 'object' || Array.isArray(data.data)) {
        throw new Error(tr('calibration.err.invalidModuleNamed', 'module {module} invalide').replace('{module}', cleanModule));
      }
      return data.data;
    }

    // C0/C1 belong to the physical port selected at boot: the primary and the
    // secondary port of one analog input have their own coefficients.
    function calibrationExtractCoeffKeys(moduleData, moduleName, bindingSelection) {
      const source = (moduleData && typeof moduleData === 'object' && !Array.isArray(moduleData)) ? moduleData : {};
      const secondary = bindingSelection === 'secondary';
      const find = (suffix) => Object.keys(source).find((key) => {
        const name = String(key || '').toLowerCase();
        return secondary ? name === 'secondary_' + suffix : (name.endsWith('_' + suffix) && !name.startsWith('secondary_'));
      }) || '';
      const c0Key = find('c0');
      const c1Key = find('c1');
      if (!c0Key || !c1Key) {
        throw new Error(tr('calibration.err.coeffNotFound', 'coefficients C0/C1 introuvables dans {module}').replace('{module}', moduleName));
      }
      return { c0Key, c1Key };
    }

    async function calibrationFetchBindingSelection(ioId) {
      const topology = await fetchIoTopology(true);
      const rows = Array.isArray(topology && topology.io_slots) ? topology.io_slots : [];
      const row = rows.find((item) => Number(item && item.io_id) === Number(ioId));
      return row && row.binding_selection ? String(row.binding_selection) : '';
    }

    function calibrationSyncSelectionUi() {
      const def = calibrationCurrentSensorDef();
      calibrationSetModeUi(def.mode);
      calibrationResetComputedUi();
      if (!calibrationContext || calibrationContext.sensorKey !== def.key) {
        calibrationContext = null;
        calibrationSetSummary('-', NaN, NaN);
      }
      calibrationSetLiveFillButtonsDisabled(!calibrationContext);
    }

    function calibrationSetLiveFillButtonsDisabled(disabled) {
      if (calibrationPoint1LiveBtn) calibrationPoint1LiveBtn.disabled = disabled;
      if (calibrationPoint2LiveBtn) calibrationPoint2LiveBtn.disabled = disabled;
      if (calibrationSingleLiveBtn) calibrationSingleLiveBtn.disabled = disabled;
    }

    async function loadCalibrationSensorConfig(prefillLive) {
      const def = calibrationCurrentSensorDef();
      if (calibrationSensorSelect && calibrationSensorSelect.value !== def.key) {
        calibrationSensorSelect.value = def.key;
      }
      calibrationSetModeUi(def.mode);
      calibrationResetComputedUi();
      calibrationSetStatus(tr('calibration.loadingSensorCfg', 'Chargement de la configuration sonde...'), 'busy');
      if (calibrationLoadBtn) calibrationLoadBtn.disabled = true;
      calibrationSetLiveFillButtonsDisabled(true);

      try {
        await calibrationEnsureDocSourcesLoaded();
        const poolSensorCfg = await calibrationFetchFlowModule('poollogic/sensors');
        let ioId = Number(poolSensorCfg[def.poollogicKey]);
        if (!Number.isFinite(ioId) || !calibrationIoModuleFromId(ioId)) {
          ioId = calibrationIoIdFromAnalogSlot(def.ioSlot);
        }
        if (!Number.isFinite(ioId) || ioId <= 0) {
          throw new Error(tr('calibration.err.ioNotConfigured', 'IO non configurée pour {sensor}').replace('{sensor}', def.label));
        }
        const ioModule = calibrationIoModuleFromId(ioId);
        if (!ioModule) {
          throw new Error(tr('calibration.err.unknownAnalogIo', 'IO analogique inconnue (id={id})').replace('{id}', String(ioId)));
        }
        const ioCfg = await calibrationFetchFlowModule(ioModule);
        const bindingSelection = await calibrationFetchBindingSelection(ioId);
        const coeffKeys = calibrationExtractCoeffKeys(ioCfg, ioModule, bindingSelection);
        const c0 = calibrationParseNumberLoose(ioCfg[coeffKeys.c0Key]);
        const c1 = calibrationParseNumberLoose(ioCfg[coeffKeys.c1Key]);
        if (!Number.isFinite(c0) || !Number.isFinite(c1)) {
          throw new Error(tr('calibration.err.invalidCoeffForModule', 'C0/C1 invalides pour {module}').replace('{module}', ioModule));
        }

        calibrationContext = {
          sensorKey: def.key,
          sensorLabel: def.label,
          mode: def.mode,
          runtimeUiId: def.runtimeUiId,
          recommendedSpan: Number(def.recommendedSpan) || 0,
          warningOffset: Number(def.warningOffset) || 0,
          ioId: ioId,
          ioModule: ioModule,
          c0Key: coeffKeys.c0Key,
          c1Key: coeffKeys.c1Key,
          c0: c0,
          c1: c1
        };

        calibrationSetSummary(ioModule, c0, c1);
        calibrationSetStatus(tr('calibration.sensorLoaded', 'Sonde {sensor} chargée.').replace('{sensor}', def.label), 'ok');
        calibrationSetLiveFillButtonsDisabled(false);

        if (prefillLive) {
          await calibrationPrefillLiveValue({ silent: true });
        }
      } catch (err) {
        calibrationContext = null;
        calibrationSetSummary('-', NaN, NaN);
        calibrationSetStatus(tr('calibration.loadFailed', 'Chargement étalonnage échoué: {err}').replace('{err}', String(err)), 'error');
      } finally {
        if (calibrationLoadBtn) calibrationLoadBtn.disabled = false;
      }
    }

    async function calibrationPrefillLiveValue(options) {
      const opts = options || {};
      if (!calibrationContext || !Number.isFinite(calibrationContext.runtimeUiId)) {
        throw new Error(tr('calibration.err.loadSensorFirst', 'chargez d\'abord une sonde'));
      }
      if (!opts.silent) {
        calibrationSetStatus(tr('calibration.readingLive', 'Lecture de la mesure live...'), 'busy');
      }

      const values = await fetchRuntimeValues([calibrationContext.runtimeUiId]);
      const runtimeValue = values.find((item) => Number(item && (item.id ?? item.runtimeId)) === calibrationContext.runtimeUiId);
      if (!runtimeValue || runtimeValue.status === 'not_found' || runtimeValue.status === 'unavailable') {
        throw new Error(tr('calibration.err.liveUnavailable', 'mesure live indisponible'));
      }
      const measured = calibrationParseNumberLoose(runtimeValue.value);
      if (!Number.isFinite(measured)) {
        throw new Error(tr('calibration.err.liveInvalid', 'mesure live invalide'));
      }

      if (opts.targetInput && typeof opts.targetInput.value === 'string') {
        opts.targetInput.value = String(measured);
      } else if (calibrationContext.mode === 'two') {
        const p1Empty = !String(calibrationPoint1Measured && calibrationPoint1Measured.value || '').trim();
        const p2Empty = !String(calibrationPoint2Measured && calibrationPoint2Measured.value || '').trim();
        if (calibrationPoint1Measured && (p1Empty || !p2Empty)) {
          calibrationPoint1Measured.value = String(measured);
        }
        if (calibrationPoint2Measured && p2Empty && !p1Empty) {
          calibrationPoint2Measured.value = String(measured);
        }
      } else if (calibrationSingleMeasured) {
        calibrationSingleMeasured.value = String(measured);
      }

      if (!opts.silent) {
        calibrationSetStatus(
          tr('calibration.liveValueFetched', 'Mesure live récupérée: {value}').replace('{value}', calibrationFormatNumber(measured, 4)),
          'ok'
        );
      }
    }

    function calibrationComputeModel() {
      if (!calibrationContext || !calibrationContext.ioModule) {
        throw new Error(tr('calibration.err.loadSensorFirst', 'chargez d\'abord une sonde'));
      }

      const oldC0 = Number(calibrationContext.c0);
      const oldC1 = Number(calibrationContext.c1);
      if (!Number.isFinite(oldC0) || !Number.isFinite(oldC1)) {
        throw new Error(tr('calibration.err.currentCoeffInvalid', 'coefficients actuels invalides'));
      }
      if (Math.abs(oldC0) < 1e-12) {
        throw new Error(tr('calibration.err.c0TooCloseZero', 'C0 actuel trop proche de 0'));
      }

      if (calibrationContext.mode === 'two') {
        const measured1 = calibrationReadInputNumber(calibrationPoint1Measured, 'Point 1 mesure affichée');
        const reference1 = calibrationReadInputNumber(calibrationPoint1Reference, 'Point 1 référence');
        const measured2 = calibrationReadInputNumber(calibrationPoint2Measured, 'Point 2 mesure affichée');
        const reference2 = calibrationReadInputNumber(calibrationPoint2Reference, 'Point 2 référence');
        if (Math.abs(measured2 - measured1) < 1e-9) {
          throw new Error(tr('calibration.err.twoMeasuredSame', 'les deux mesures affichées doivent être différentes'));
        }

        const raw1 = (measured1 - oldC1) / oldC0;
        const raw2 = (measured2 - oldC1) / oldC0;
        if (!Number.isFinite(raw1) || !Number.isFinite(raw2)) {
          throw new Error(tr('calibration.err.rawConversionImpossible', 'conversion brute impossible'));
        }
        if (Math.abs(raw2 - raw1) < 1e-12) {
          throw new Error(tr('calibration.err.rawPointsTooClose', 'les points bruts sont trop proches'));
        }

        const newC0 = (reference2 - reference1) / (raw2 - raw1);
        const newC1 = reference1 - (newC0 * raw1);
        if (!Number.isFinite(newC0) || !Number.isFinite(newC1)) {
          throw new Error(tr('calibration.err.coeffCalcImpossible', 'calcul des coefficients impossible'));
        }

        return {
          mode: 'two',
          sensorLabel: calibrationContext.sensorLabel,
          moduleName: calibrationContext.ioModule,
          oldC0,
          oldC1,
          newC0,
          newC1,
          measured1,
          measured2,
          reference1,
          reference2,
          raw1,
          raw2,
          spanMeasured: Math.abs(measured2 - measured1),
          spanReference: Math.abs(reference2 - reference1),
          warningOffset: calibrationContext.warningOffset,
          recommendedSpan: calibrationContext.recommendedSpan
        };
      }

      const measured = calibrationReadInputNumber(calibrationSingleMeasured, 'Mesure affichée');
      const reference = calibrationReadInputNumber(calibrationSingleReference, 'Référence');
      const raw = (measured - oldC1) / oldC0;
      if (!Number.isFinite(raw)) {
        throw new Error(tr('calibration.err.rawConversionImpossible', 'conversion brute impossible'));
      }
      const newC0 = oldC0;
      const newC1 = reference - (newC0 * raw);
      if (!Number.isFinite(newC1)) {
        throw new Error(tr('calibration.err.c1CalcImpossible', 'calcul C1 impossible'));
      }

      return {
        mode: 'one',
        sensorLabel: calibrationContext.sensorLabel,
        moduleName: calibrationContext.ioModule,
        oldC0,
        oldC1,
        newC0,
        newC1,
        measured,
        reference,
        raw,
        warningOffset: calibrationContext.warningOffset,
        recommendedSpan: 0
      };
    }

    function calibrationBuildChecks(model) {
      const checks = [];
      if (!model || typeof model !== 'object') return checks;

      if (model.mode === 'two') {
        if (model.recommendedSpan > 0) {
          if (model.spanReference < model.recommendedSpan) {
            checks.push({
              tone: 'warn',
              label: tr('calibration.check.warn', 'Alerte'),
              text: tr('calibration.check.spanWeak', 'L\'écart entre références est faible ({value}). Élargissez les points pour une meilleure précision.')
                .replace('{value}', calibrationFormatNumber(model.spanReference, 3))
            });
          } else {
            checks.push({
              tone: 'ok',
              label: tr('calibration.check.ok', 'OK'),
              text: tr('calibration.check.spanOk', 'Écart entre références correct ({value}).')
                .replace('{value}', calibrationFormatNumber(model.spanReference, 3))
            });
          }
        }
        // External differential pH probes have a negative slope: only a sign
        // change (or a null slope) reveals swapped points.
        if (model.newC0 * model.oldC0 <= 0) {
          checks.push({
            tone: 'warn',
            label: tr('calibration.check.warn', 'Alerte'),
            text: tr('calibration.check.c0Invalid', 'La pente C0 calculée est nulle ou de signe inversé. Vérifiez l\'ordre des points et les valeurs saisies.')
          });
        } else {
          checks.push({
            tone: 'ok',
            label: tr('calibration.check.ok', 'OK'),
            text: tr('calibration.check.c0Ok', 'La pente C0 calculée est cohérente.')
          });
        }
      } else {
        const offsetDelta = Math.abs(model.reference - model.measured);
        if (offsetDelta > model.warningOffset && model.warningOffset > 0) {
          checks.push({
            tone: 'warn',
            label: tr('calibration.check.warn', 'Alerte'),
            text: tr('calibration.check.offsetHigh', 'Décalage important ({value}). Vérifiez la référence.')
              .replace('{value}', calibrationFormatNumber(offsetDelta, 3))
          });
        } else {
          checks.push({
            tone: 'ok',
            label: tr('calibration.check.ok', 'OK'),
            text: tr('calibration.check.offsetOk', 'Décalage mesuré compatible avec un étalonnage 1 point.')
          });
        }
      }

      checks.push({
        tone: 'info',
        label: tr('menu.info', 'infos/about'),
        text: tr('calibration.check.moduleTargeted', 'Module ciblé: {module}').replace('{module}', model.moduleName)
      });
      return checks;
    }

    function calibrationRenderPreview(model) {
      if (!calibrationPreview) return;
      calibrationPreview.hidden = false;
      const modeLabel = model.mode === 'two'
        ? tr('calibration.mode.two.title', 'Étalonnage 2 points')
        : tr('calibration.mode.one.title', 'Étalonnage 1 point');
      const rows = [];
      if (model.mode === 'two') {
        rows.push({
          label: 'C0',
          current: calibrationFormatNumber(model.oldC0, 6),
          next: calibrationFormatNumber(model.newC0, 6)
        });
      }
      rows.push({
        label: 'C1',
        current: calibrationFormatNumber(model.oldC1, 6),
        next: calibrationFormatNumber(model.newC1, 6)
      });
      const rowsHtml = rows.map((row) =>
        '<span class="calibration-preview-row-label">' + row.label + '</span>' +
        '<span class="calibration-preview-value calibration-preview-value-current">' + row.current + '</span>' +
        '<b class="calibration-preview-value calibration-preview-value-new">' + row.next + '</b>'
      ).join('');
      const noteHtml = model.mode === 'two'
        ? ''
        : '<div class="calibration-preview-note">' + tr('calibration.preview.onePointNote', 'C0 conservé en mode 1 point (offset).') + '</div>';
      calibrationPreview.innerHTML =
        '<div class="calibration-preview-head">'
          + tr('calibration.preview.head', '{mode} prête pour {sensor}')
            .replace('{mode}', modeLabel)
            .replace('{sensor}', model.sensorLabel)
          + '</div>' +
        '<div class="calibration-preview-grid">' +
          '<span class="calibration-preview-col-head">' + tr('calibration.preview.coefficient', 'Coefficient') + '</span>' +
          '<span class="calibration-preview-col-head">' + tr('calibration.preview.current', 'Actuel') + '</span>' +
          '<span class="calibration-preview-col-head">' + tr('calibration.preview.new', 'Nouveau') + '</span>' +
          rowsHtml +
        '</div>' +
        noteHtml;
    }

    function calibrationRenderChecks(checks) {
      if (!calibrationChecks) return;
      const entries = Array.isArray(checks) ? checks : [];
      if (entries.length === 0) {
        calibrationChecks.hidden = true;
        calibrationChecks.innerHTML = '';
        return;
      }
      calibrationChecks.hidden = false;
      calibrationChecks.innerHTML = '';
      entries.forEach((entry) => {
        const row = document.createElement('div');
        row.className = 'calibration-check-line is-' + (entry && entry.tone ? entry.tone : 'info');

        const pill = document.createElement('span');
        pill.className = 'calibration-check-pill';
        pill.textContent = String(entry && entry.label ? entry.label : tr('menu.info', 'infos/about'));
        row.appendChild(pill);

        const text = document.createElement('span');
        text.className = 'calibration-check-text';
        text.textContent = String(entry && entry.text ? entry.text : '');
        row.appendChild(text);

        calibrationChecks.appendChild(row);
      });
    }

    function runCalibrationCompute() {
      try {
        const model = calibrationComputeModel();
        calibrationComputed = model;
        calibrationRenderPreview(model);
        calibrationRenderChecks(calibrationBuildChecks(model));
        if (calibrationApplyBtn) calibrationApplyBtn.disabled = false;
        calibrationSetStatus(tr('calibration.computeDone', 'Nouveaux coefficients calculés. Vous pouvez appliquer.'), 'ok');
      } catch (err) {
        calibrationResetComputedUi();
        calibrationSetStatus(tr('calibration.computeFailed', 'Calcul étalonnage échoué: {err}').replace('{err}', String(err)), 'error');
      }
    }

    async function applyCalibrationResult() {
      if (!calibrationContext || !calibrationComputed) return;
      if (calibrationApplyBtn) calibrationApplyBtn.disabled = true;
      calibrationSetStatus(tr('calibration.applyInProgress', 'Application des coefficients sur flow.io...'), 'busy');

      try {
        const patch = {};
        patch[calibrationContext.ioModule] = {
          [calibrationContext.c0Key]: calibrationPatchNumber(calibrationComputed.newC0),
          [calibrationContext.c1Key]: calibrationPatchNumber(calibrationComputed.newC1)
        };

        const response = await fetchJsonResponse(
          '/api/flowcfg/apply',
          createFormPostOptions({ patch: JSON.stringify(patch) }),
          fetchWithBusyRetry
        );
        if (!response.res.ok || !response.data || response.data.ok !== true) {
          throw new Error(formatFlowCfgApplyError(response.data));
        }

        await loadCalibrationSensorConfig(false);
        calibrationSetStatus(tr('calibration.applySuccess', 'Étalonnage appliqué avec succès.'), 'ok');
      } catch (err) {
        calibrationSetStatus(tr('calibration.applyFailed', 'Application étalonnage échouée: {err}').replace('{err}', String(err)), 'error');
        if (calibrationApplyBtn) calibrationApplyBtn.disabled = !calibrationComputed;
      }
    }

    function stopWifiScanPolling() {
      wifiScanPoller.stop();
    }

    function scheduleWifiScanPolling() {
      wifiScanPoller.schedule(1200);
    }

    function renderWifiScanList(data) {
      const networks = (data && Array.isArray(data.networks)) ? data.networks : [];
      const currentSsid = (wifiSsid.value || '').trim();
      const prevSelected = wifiSsidList.value || '';
      const maxWifiOptionLabelLen = 56;

      wifiSsidList.innerHTML = '';
      const manualOpt = document.createElement('option');
      manualOpt.value = '';
      manualOpt.textContent = 'Saisie manuelle';
      wifiSsidList.appendChild(manualOpt);

      for (const net of networks) {
        if (!net || typeof net.ssid !== 'string' || net.ssid.length === 0) continue;
        if (net.hidden) continue;
        const opt = document.createElement('option');
        const secureSuffix = net.secure ? ' (securise)' : ' (ouvert)';
        const rssiSuffix = Number.isFinite(net.rssi) ? (' ' + net.rssi + ' dBm') : '';
        const fullLabel = net.ssid + secureSuffix + rssiSuffix;
        opt.value = net.ssid;
        opt.textContent = fullLabel.length > maxWifiOptionLabelLen
            ? (fullLabel.slice(0, maxWifiOptionLabelLen - 1) + '…')
            : fullLabel;
        wifiSsidList.appendChild(opt);
      }

      const values = Array.from(wifiSsidList.options).map((o) => o.value);
      if (currentSsid && values.includes(currentSsid)) {
        wifiSsidList.value = currentSsid;
      } else if (prevSelected && values.includes(prevSelected)) {
        wifiSsidList.value = prevSelected;
      } else {
        wifiSsidList.value = '';
      }
    }

    function updateWifiScanStatusText(data, reqError) {
      if (reqError) {
        wifiConfigStatus.textContent = 'Scan réseau indisponible: ' + reqError;
        return;
      }
      if (!data || data.ok !== true) {
        wifiConfigStatus.textContent = 'Scan réseau : réponse invalide.';
        return;
      }

      const running = !!data.running;
      const requested = !!data.requested;
      const count = Number.isFinite(data.count) ? data.count : 0;
      const totalFound = Number.isFinite(data.total_found) ? data.total_found : count;
      if (running || requested) {
        wifiConfigStatus.textContent = 'Scan réseau en cours...';
        return;
      }
      if (count > 0) {
        wifiConfigStatus.textContent = 'Scan réseau terminé : ' + count + ' réseaux affichés (' + totalFound + ' détectés).';
        return;
      }
      wifiConfigStatus.textContent = 'Aucun réseau visible détecté.';
    }

    function toBool(v) {
      if (typeof v === 'boolean') return v;
      if (typeof v === 'number') return v !== 0;
      if (typeof v === 'string') {
        const s = v.trim().toLowerCase();
        return s === '1' || s === 'true' || s === 'on' || s === 'yes';
      }
      return false;
    }

    async function requestWifiScan(force) {
      return fetchOkJson('/api/wifi/scan', createFormPostOptions({
        force: force ? '1' : '0'
      }), 'échec démarrage scan');
    }

    async function refreshWifiScanStatus(triggerScan) {
      try {
        if (triggerScan) {
          await requestWifiScan(true);
        }
        const data = await fetchOkJson('/api/wifi/scan', { cache: 'no-store' }, 'échec lecture état');

        renderWifiScanList(data);
        updateWifiScanStatusText(data, null);

        if (data.running || data.requested) {
          scheduleWifiScanPolling();
        } else {
          stopWifiScanPolling();
        }
      } catch (err) {
        stopWifiScanPolling();
        updateWifiScanStatusText(null, err);
      }
    }

    async function loadWifiConfig() {
      try {
        const data = await fetchOkJson('/api/wifi/config', { cache: 'no-store' }, 'chargement réseau indisponible');
        wifiEnabled.checked = toBool(data.enabled);
        wifiSsid.value = data.ssid || '';
        wifiPass.value = data.pass || '';
        wifiConfigStatus.textContent = 'Configuration réseau chargée.';
      } catch (err) {
        wifiConfigStatus.textContent = 'Chargement réseau échoué: ' + err;
      }
    }

    async function saveWifiConfig() {
      await fetchOkJson('/api/wifi/config', createFormPostOptions({
        enabled: wifiEnabled.checked ? '1' : '0',
        ssid: wifiSsid.value.trim(),
        pass: wifiPass.value
      }), 'échec application');
      wifiConfigStatus.textContent = 'Configuration réseau appliquée (reconnexion en cours).';
    }

    function nettoyerNomFlowCfg(moduleName) {
      return String(moduleName || '').trim().replace(/^\/+|\/+$/g, '');
    }

    function cheminFlowCfgCourant() {
      return flowCfgPath.length > 0 ? flowCfgPath.join('/') : '';
    }

    function cfgPathHasPrefix(pathValue, prefix) {
      const cleanPath = nettoyerNomFlowCfg(pathValue);
      const cleanPrefix = nettoyerNomFlowCfg(prefix);
      if (!cleanPrefix) return true;
      return cleanPath === cleanPrefix || cleanPath.startsWith(cleanPrefix + '/');
    }

    function cfgDocPathCandidates(pathValue) {
      const cleanDisplay = nettoyerNomFlowCfg(pathValue);
      const candidates = [];
      const pushCandidate = (candidate) => {
        const cleanCandidate = nettoyerNomFlowCfg(candidate);
        if (!cleanCandidate) return;
        if (candidates.indexOf(cleanCandidate) >= 0) return;
        candidates.push(cleanCandidate);
      };

      let mappedStore = null;
      for (const alias of cfgTreeAliases) {
        if (!cfgPathHasPrefix(cleanDisplay, alias.display)) continue;
        if (!mappedStore || alias.display.length > mappedStore.display.length) {
          mappedStore = alias;
        }
      }

      if (mappedStore) {
        pushCandidate(mappedStore.store + cleanDisplay.slice(mappedStore.display.length));
      }

      pushCandidate(cleanDisplay);
      return candidates;
    }

    function cfgStorePathFromDisplayPath(pathValue) {
      const cleanDisplay = nettoyerNomFlowCfg(pathValue);
      if (!cleanDisplay) return '';
      for (const branch of cfgTreeVirtualBranches) {
        if (branch.display === cleanDisplay) return null;
      }
      const candidates = cfgDocPathCandidates(cleanDisplay);
      return candidates.length > 0 ? candidates[0] : cleanDisplay;
    }

    function cfgDisplayPathFromStorePath(pathValue) {
      const cleanStore = nettoyerNomFlowCfg(pathValue);
      if (!cleanStore) return '';
      let bestAlias = null;
      for (const alias of cfgTreeAliases) {
        if (!cfgPathHasPrefix(cleanStore, alias.store)) continue;
        if (!bestAlias || alias.store.length > bestAlias.store.length) {
          bestAlias = alias;
        }
      }
      if (!bestAlias) return cleanStore;
      return bestAlias.display + cleanStore.slice(bestAlias.store.length);
    }

    function cfgVirtualChildrenForDisplayPath(pathValue) {
      const cleanPath = nettoyerNomFlowCfg(pathValue);
      for (const branch of cfgTreeVirtualBranches) {
        if (branch.display === cleanPath) {
          return branch.children.slice().sort((a, b) => a.localeCompare(b));
        }
      }
      return null;
    }

    function cfgIsAliasStoreShadowPath(pathValue) {
      const cleanPath = nettoyerNomFlowCfg(pathValue);
      if (!cleanPath) return false;
      for (const alias of cfgTreeAliases) {
        const inStoreBranch = cfgPathHasPrefix(cleanPath, alias.store) || cfgPathHasPrefix(alias.store, cleanPath);
        if (!inStoreBranch) continue;
        const inDisplayBranch = cfgPathHasPrefix(cleanPath, alias.display) || cfgPathHasPrefix(alias.display, cleanPath);
        if (!inDisplayBranch) return true;
      }
      return false;
    }

    function cfgChildTokenForDisplayPath(parentPath, childPath) {
      const cleanParent = nettoyerNomFlowCfg(parentPath);
      const cleanChild = nettoyerNomFlowCfg(childPath);
      if (!cleanChild) return '';
      if (!cleanParent) {
        const rootSegments = cleanChild.split('/');
        return rootSegments.length > 0 ? rootSegments[0] : '';
      }
      if (!cfgPathHasPrefix(cleanChild, cleanParent) || cleanChild === cleanParent) {
        return '';
      }
      const suffix = cleanChild.slice(cleanParent.length + 1);
      const slashIndex = suffix.indexOf('/');
      return slashIndex >= 0 ? suffix.slice(0, slashIndex) : suffix;
    }

    function cfgPathLabel(pathValue) {
      const cleanPath = nettoyerNomFlowCfg(pathValue);
      if (!cleanPath) return 'Racine';
      const segs = cleanPath.split('/');
      return segs[segs.length - 1] || cleanPath;
    }

    function cfgTreeNodeRefInfo(pathValue) {
      const cleanPath = nettoyerNomFlowCfg(pathValue);
      if (!cleanPath) return null;
      const matchIo = cleanPath.match(/^io\/input\/(?:analog\/)?(a\d{2})$/i)
        || cleanPath.match(/^io\/input\/(?:digital\/)?(i\d{2})$/i)
        || cleanPath.match(/^io\/output\/(d\d{2})$/i);
      const matchValue = cleanPath.match(/^io\/value\/(v\d{2})$/i);
      const match = matchIo || matchValue;
      if (match) {
        const ref = String(match[1] || '').toLowerCase();
        if (!ref) return null;
        return {
          type: 'io',
          ref: ref,
          modulePath: cleanPath,
          nameKey: matchValue ? 'name' : ref + '_name'
        };
      }
      return null;
    }

    // Avoid flooding the ESP32 web server when a large IO subtree is expanded.
    async function acquireCfgTreeNameReadSlot() {
      if (cfgTreeNameActiveReads < cfgTreeNameMaxConcurrentReads) {
        cfgTreeNameActiveReads += 1;
        return;
      }
      await new Promise((resolve) => cfgTreeNameWaiters.push(resolve));
    }

    function releaseCfgTreeNameReadSlot() {
      const next = cfgTreeNameWaiters.shift();
      if (next) next(); // Transfer the occupied slot to the next reader.
      else cfgTreeNameActiveReads = Math.max(0, cfgTreeNameActiveReads - 1);
    }

    async function fetchCfgTreeNodeTextName(pathValue) {
      const cleanPath = nettoyerNomFlowCfg(pathValue);
      const info = cfgTreeNodeRefInfo(cleanPath);
      if (!info || info.type !== 'io') return;
      if (typeof cfgTreeNodeTextNames[cleanPath] !== 'undefined') return;
      if (cfgTreeNodeTextNamePending.has(cleanPath)) return;

      cfgTreeNodeTextNamePending.add(cleanPath);
      const generation = cfgTreeNameGeneration;
      await acquireCfgTreeNameReadSlot();
      try {
        // Ignore queued or in-flight results from before a configuration update.
        if (generation !== cfgTreeNameGeneration) return;
        const storePath = cfgStorePathFromDisplayPath(cleanPath) || info.modulePath;
        if (!storePath) return;
        const url = '/api/flowcfg/module?name=' + encodeURIComponent(storePath);
        const res = await fetchWithBusyRetry(url, { cache: 'no-store' });
        const data = await res.json().catch(() => null);
        if (generation !== cfgTreeNameGeneration) return;
        if (!res.ok || !data || data.ok !== true || typeof data.data !== 'object') {
          cfgTreeNodeTextNames[cleanPath] = '';
          return;
        }
        const raw = data.data[info.nameKey];
        cfgTreeNodeTextNames[cleanPath] = (typeof raw === 'string') ? raw.trim() : '';
      } catch (err) {
        if (generation === cfgTreeNameGeneration) cfgTreeNodeTextNames[cleanPath] = '';
      } finally {
        releaseCfgTreeNameReadSlot();
        if (generation === cfgTreeNameGeneration) {
          cfgTreeNodeTextNamePending.delete(cleanPath);
          updateCfgTreeVisibleNodeLabel(cleanPath);
        }
      }
    }

    function updateCfgTreeVisibleNodeLabel(pathValue) {
      const current = cfgTreeVisibleNameLabels.get(pathValue);
      if (!current) return; // Hidden / collapsed: cached label applies on expansion.
      const cached = cfgTreeNodeTextNames[pathValue];
      if (typeof cached === 'undefined') return;
      const info = cfgTreeNodeRefInfo(pathValue);
      if (!info) return;
      const label = typeof cached === 'string' && cached.length > 0
        ? (info.ref + ' [' + cached + ']') : info.ref;
      current.label.textContent = label;
      current.toggle.setAttribute('aria-label',
        current.toggle.disabled ? (label + ' sans sous-branche') : ('Afficher ' + label));
    }

    function cfgTreeDecoratedNodeLabel(pathValue, baseLabel) {
      const cleanPath = nettoyerNomFlowCfg(pathValue);
      const info = cfgTreeNodeRefInfo(cleanPath);
      if (!info) return baseLabel;

      const ref = info.ref || String(baseLabel || '').trim();
      if (!ref) return baseLabel;

      const cached = cfgTreeNodeTextNames[cleanPath];
      if (typeof cached !== 'undefined') {
        return (typeof cached === 'string' && cached.length > 0) ? (ref + ' [' + cached + ']') : ref;
      }
      // A single compact snapshot supplies every output name, including
      // unbound slots. Never enqueue 24 complete module reads on expansion.
      if (info.ref.startsWith('d')) ensureFlowCfgPoolDeviceOptions().catch(() => {});
      else fetchCfgTreeNodeTextName(cleanPath).catch(() => {});
      return ref;
    }

    function clearCfgTreeNodeTextNameCache() {
      cfgTreeNameGeneration += 1;
      flowCfgPoolDeviceOptionsTs = 0;
      flowCfgPoolDeviceOptionsPromise = null;
      cfgTreeNodeTextNames = {};
      cfgTreeNodeTextNamePending = new Set();
    }

    function flowCfgTitreDepuisChemin(pathValue) {
      const cleanPath = nettoyerNomFlowCfg(pathValue);
      if (!cleanPath) return 'Racine';
      const segs = cleanPath.split('/');
      let prefix = '';
      return segs.map((seg) => {
        prefix = prefix ? (prefix + '/' + seg) : seg;
        return cfgPathLabel(prefix);
      }).join(' / ');
    }

    function cfgCacheKey(prefix) {
      const p = nettoyerNomFlowCfg(prefix);
      return p.length > 0 ? p : '__root__';
    }

    function cfgFilteredChildren(prefix) {
      const p = nettoyerNomFlowCfg(prefix);
      const node = flowCfgChildrenCache[cfgCacheKey(p)];
      if (!node || !Array.isArray(node.children)) return [];
      return node.children
        .filter((name) => {
          const childPath = p ? (p + '/' + name) : name;
          return !isConfigPathHidden(childPath) && !cfgIsAliasStoreShadowPath(childPath);
        })
        .slice();
    }

    function cfgExpandAncestors(pathValue) {
      const cleanPath = nettoyerNomFlowCfg(pathValue);
      if (!cleanPath) return;
      const segs = cleanPath.split('/');
      let prefix = '';
      for (let i = 0; i < segs.length; ++i) {
        prefix = prefix ? (prefix + '/' + segs[i]) : segs[i];
        flowCfgExpandedNodes.add(prefix);
      }
    }

    function cfgNodeForPath(pathValue) {
      const cleanPath = nettoyerNomFlowCfg(pathValue);
      return flowCfgChildrenCache[cfgCacheKey(cleanPath)] || null;
    }

    // Bound the entire read, including the body, even if the ESP stops
    // responding after the HTTP headers. All editor reads share two slots.
    async function fetchConfigJson(url, message, timeoutMs = 6000) {
      const controller = new AbortController();
      let timer;
      const deadline = new Promise((_, reject) => {
        timer = setTimeout(() => {
          reject(new Error(message + ' (timeout)'));
          controller.abort();
        }, timeoutMs);
      });
      try {
        return await Promise.race([
          fetchOkJson(url, {cache:'no-store', signal:controller.signal}, message), deadline
        ]);
      } finally {
        clearTimeout(timer);
      }
    }

    async function chargerCfgChildren(prefix, forceReload) {
      const p = nettoyerNomFlowCfg(prefix);
      const cache = flowCfgChildrenCache;
      const key = cfgCacheKey(p);
      if (!forceReload && cache[key]) {
        return cache[key];
      }

      const virtualChildren = cfgVirtualChildrenForDisplayPath(p);
      if (virtualChildren) {
        const node = {
          prefix: p,
          hasExact: false,
          children: virtualChildren.filter((name) => {
            const childPath = p ? (p + '/' + name) : name;
            return !isConfigPathHidden(childPath) && !cfgIsAliasStoreShadowPath(childPath);
          })
        };
        cache[key] = node;
        return node;
      }

      const storePrefix = cfgStorePathFromDisplayPath(p);
      const baseUrl = '/api/flowcfg/children';
      const url = storePrefix && storePrefix.length > 0
        ? (baseUrl + '?prefix=' + encodeURIComponent(storePrefix))
        : baseUrl;
      const data = await fetchConfigJson(url, 'liste enfants indisponible');
      if (!Array.isArray(data.children)) {
        throw new Error(extractApiErrorMessage(data, 'liste enfants indisponible'));
      }

      const children = data.children
        .filter((name) => typeof name === 'string' && name.length > 0)
        .map((name) => nettoyerNomFlowCfg(name))
        .filter((name) => name.length > 0)
        .map((child) => {
          const storeChildPath = storePrefix ? (storePrefix + '/' + child) : child;
          return cfgDisplayPathFromStorePath(storeChildPath);
        })
        .map((displayChildPath) => cfgChildTokenForDisplayPath(p, displayChildPath))
        .filter((name) => name.length > 0)
        .filter((name) => {
          const childPath = p ? (p + '/' + name) : name;
          return !isConfigPathHidden(childPath) && !cfgIsAliasStoreShadowPath(childPath);
        });

      const node = {
        prefix: p,
        hasExact: !!data.has_exact,
        children: Array.from(new Set(children)).sort((a, b) => a.localeCompare(b))
      };
      cache[key] = node;
      return node;
    }

    async function ensureCfgPathLoaded(pathValue, forceReload) {
      const cleanPath = nettoyerNomFlowCfg(pathValue);
      await chargerCfgChildren('', !!forceReload);
      if (!cleanPath) return cfgNodeForPath('');

      const segs = cleanPath.split('/');
      let prefix = '';
      let node = null;
      for (let i = 0; i < segs.length; ++i) {
        prefix = prefix ? (prefix + '/' + segs[i]) : segs[i];
        node = await chargerCfgChildren(prefix, !!forceReload);
      }
      return node;
    }

    function currentCfgTreePath() {
      return cheminFlowCfgCourant();
    }

    function cfgStoreLabel() {
      return tr('cfg.flow', 'Config Store flow.io');
    }

    function renderFlowCfgCurrentPath(pathValue, node) {
      const cleanPath = nettoyerNomFlowCfg(pathValue);
      const childCount = cfgFilteredChildren(cleanPath).length;
      const level = cleanPath ? cleanPath.split('/').length : 0;
      const hasExact = !!(node && node.hasExact);
      const sourceLabel = cfgStoreLabel();

      flowCfgPathLabel.textContent = cleanPath ? (sourceLabel + ' / ' + flowCfgTitreDepuisChemin(cleanPath)) : sourceLabel;
      flowCfgPathLabel.setAttribute('aria-label', cleanPath ? (tr('config.branch', 'Branche') + ' ' + cleanPath) : sourceLabel);
      flowCfgApplyBtn.textContent = tr('config.apply', 'Appliquer');
      if (flowCfgResetBtn) {
        const pathToCheck = String(cfgStorePathFromDisplayPath(cleanPath) || cleanPath);
        flowCfgResetBtn.hidden =
          !/^io\/input\/(?:a(?:0[0-9]|1[0-9]|2[0-3])|i(?:0[0-9]|1[0-5]))$/i.test(pathToCheck) &&
          !/^io\/input\/(?:analog\/a(?:0[0-9]|1[0-9]|2[0-3])|digital\/i(?:0[0-9]|1[0-5]))$/i.test(cleanPath);
      }

      if (!cleanPath) {
        flowCfgPathMeta.textContent = childCount > 0
          ? (childCount + ' branche(s) disponible(s) dans ' + sourceLabel + '.')
          : ('Aucune branche disponible dans ' + sourceLabel + '.');
        return;
      }

      const details = [];
      details.push(tr('config.level', 'Niveau') + ' ' + level);
      if (hasExact) {
        details.push(tr('config.variablesConfigurable', 'variables configurables'));
      }
      if (childCount > 0) {
        details.push(childCount + ' ' + tr('config.subBranches', 'sous-branche(s)'));
      }
      if (details.length === 0) {
        details.push(tr('config.branchEmpty', 'branche vide'));
      }
      flowCfgPathMeta.textContent = details.join(' | ');
    }

    function buildFlowCfgTreeItem(pathValue) {
      const cleanPath = nettoyerNomFlowCfg(pathValue);
      const label = cfgTreeDecoratedNodeLabel(cleanPath, cfgPathLabel(cleanPath));
      const cachedNode = cfgNodeForPath(cleanPath);
      const children = cfgFilteredChildren(cleanPath);
      const isExpanded = flowCfgExpandedNodes.has(cleanPath);
      const isSelected = cleanPath === currentCfgTreePath();
      const hasKnownChildren = children.length > 0;
      const canExpand = !cachedNode || hasKnownChildren;

      const item = document.createElement('li');
      item.className = 'cfg-tree-item';
      item.setAttribute('role', 'treeitem');
      item.setAttribute('aria-expanded', canExpand ? String(isExpanded) : 'false');

      const row = document.createElement('div');
      row.className = 'cfg-tree-row' + (canExpand ? '' : ' is-leaf');

      const toggle = document.createElement('button');
      toggle.type = 'button';
      toggle.className = 'cfg-tree-toggle' + (isExpanded ? ' is-expanded' : '') + (canExpand ? '' : ' is-leaf');
      toggle.setAttribute('aria-label', canExpand ? ('Afficher ' + label) : (label + ' sans sous-branche'));
      if (canExpand) {
        const glyph = document.createElement('span');
        glyph.className = 'cfg-tree-toggle-glyph' + (isExpanded ? ' is-minus' : ' is-plus');
        glyph.textContent = isExpanded ? '-' : '+';
        toggle.appendChild(glyph);
      }
      toggle.disabled = !canExpand;
      if (canExpand) {
        toggle.addEventListener('click', async (event) => {
          event.stopPropagation();
          await toggleFlowCfgBranch(cleanPath);
        });
      }
      row.appendChild(toggle);

      const nodeBtn = document.createElement('button');
      nodeBtn.type = 'button';
      nodeBtn.className = 'cfg-tree-node'
        + (isSelected ? ' is-selected' : '')
        + (cachedNode && cachedNode.hasExact ? ' is-exact' : '');
      nodeBtn.setAttribute('aria-current', isSelected ? 'true' : 'false');
      nodeBtn.addEventListener('click', async () => {
        if (canExpand && isExpanded) {
          await toggleFlowCfgBranch(cleanPath);
          return;
        }
        await selectFlowCfgPath(cleanPath, false);
      });

      const nodeLabel = document.createElement('span');
      nodeLabel.className = 'cfg-tree-node-label';
      nodeLabel.textContent = label;
      if (cfgTreeNodeRefInfo(cleanPath)) {
        cfgTreeVisibleNameLabels.set(cleanPath, { label: nodeLabel, toggle: toggle });
      }
      nodeBtn.appendChild(nodeLabel);
      row.appendChild(nodeBtn);
      item.appendChild(row);

      if (isExpanded && hasKnownChildren) {
        const group = document.createElement('ul');
        group.className = 'cfg-tree-group is-nested';
        group.setAttribute('role', 'group');
        children.forEach((child) => {
          const childPath = cleanPath ? (cleanPath + '/' + child) : child;
          group.appendChild(buildFlowCfgTreeItem(childPath));
        });
        item.appendChild(group);
      }

      return item;
    }

    function buildCfgTreeRootItem(label, expanded, children) {
      const item = document.createElement('li');
      item.className = 'cfg-tree-item cfg-tree-item-root';
      item.setAttribute('role', 'treeitem');
      item.setAttribute('aria-expanded', children.length > 0 ? String(expanded) : 'false');

      const row = document.createElement('div');
      row.className = 'cfg-tree-row cfg-tree-root-row';

      const toggle = document.createElement('button');
      toggle.type = 'button';
      toggle.className = 'cfg-tree-toggle' + (expanded ? ' is-expanded' : '') + (children.length > 0 ? '' : ' is-leaf');
      if (children.length > 0) {
        const glyph = document.createElement('span');
        glyph.className = 'cfg-tree-toggle-glyph' + (expanded ? ' is-minus' : ' is-plus');
        glyph.textContent = expanded ? '-' : '+';
        toggle.appendChild(glyph);
      }
      toggle.disabled = children.length === 0;
      toggle.setAttribute('aria-label', expanded ? ('Replier ' + label) : ('Afficher ' + label));
      toggle.addEventListener('click', async (event) => {
        event.stopPropagation();
        flowCfgRootExpanded = !flowCfgRootExpanded;
        renderFlowCfgTree();
      });
      row.appendChild(toggle);

      const labelBtn = document.createElement('button');
      labelBtn.type = 'button';
      labelBtn.className = 'cfg-tree-root-label' + (!currentCfgTreePath() ? ' is-selected' : '');
      labelBtn.textContent = label;
      labelBtn.addEventListener('click', async () => {
        await selectFlowCfgPath('', false);
      });
      row.appendChild(labelBtn);
      item.appendChild(row);

      if (expanded && children.length > 0) {
        const group = document.createElement('ul');
        group.className = 'cfg-tree-group cfg-tree-group-root';
        group.setAttribute('role', 'group');
        children.forEach((child) => {
          group.appendChild(buildFlowCfgTreeItem(child));
        });
        item.appendChild(group);
      }

      return item;
    }

    function renderFlowCfgTree() {
      const savedScrollTop = flowCfgTree.scrollTop;
      cfgTreeVisibleNameLabels.clear();
      flowCfgTree.innerHTML = '';
      const children = cfgFilteredChildren('');

      const roots = document.createElement('ul');
      roots.className = 'cfg-tree-group';
      roots.setAttribute('role', 'tree');
      roots.appendChild(buildCfgTreeRootItem(cfgStoreLabel(), flowCfgRootExpanded, children));
      flowCfgTree.appendChild(roots);
      flowCfgTree.scrollTop = savedScrollTop;
    }

    function renderFlowCfgTreeSkeleton() {
      const savedScrollTop = flowCfgTree.scrollTop;
      cfgTreeVisibleNameLabels.clear();
      flowCfgTree.innerHTML = '';
      const skeleton = document.createElement('div');
      skeleton.className = 'cfg-tree-skeleton';
      [100, 88, 92, 78, 84].forEach((width, index) => {
        const line = document.createElement('div');
        line.className = 'skeleton-line cfg-tree-skeleton-line' + (index > 1 ? ' is-indented' : '');
        line.style.width = width + '%';
        skeleton.appendChild(line);
      });
      flowCfgTree.appendChild(skeleton);
      flowCfgTree.scrollTop = savedScrollTop;
    }

    function restoreFlowCfgTreeScroll(scrollTop) {
      if (!flowCfgTree || !Number.isFinite(scrollTop)) return;
      flowCfgTree.scrollTop = scrollTop;
      requestAnimationFrame(() => {
        if (!flowCfgTree) return;
        flowCfgTree.scrollTop = scrollTop;
      });
    }

    async function toggleFlowCfgBranch(pathValue) {
      const cleanPath = nettoyerNomFlowCfg(pathValue);
      if (!cleanPath) return;
      if (flowCfgExpandedNodes.has(cleanPath)) {
        flowCfgExpandedNodes.delete(cleanPath);
        renderFlowCfgTree();
        return;
      }
      try {
        flowCfgStatus.textContent = 'Chargement des sous-branches...';
        await chargerCfgChildren(cleanPath, false);
        flowCfgExpandedNodes.add(cleanPath);
        renderFlowCfgTree();
        flowCfgStatus.textContent = 'Sous-branches chargees.';
      } catch (err) {
        flowCfgStatus.textContent = 'Chargement des sous-branches echoue: ' + err;
      }
    }

    async function selectFlowCfgPath(pathValue, forceReload) {
      const selection = ++flowCfgLoadId;
      const preservedTreeScrollTop = flowCfgTree ? flowCfgTree.scrollTop : 0;
      beginFlowCfgLoading('Chargement de la configuration...', { tree: false, detail: true });
      const cleanPath = nettoyerNomFlowCfg(pathValue);
      try {
        const storePath = cfgStorePathFromDisplayPath(cleanPath);
        const node = await ensureCfgPathLoaded(cleanPath, !!forceReload);
        if (selection !== flowCfgLoadId) return;
        flowCfgPath = cleanPath ? cleanPath.split('/') : [];
        flowCfgRootExpanded = true;
        cfgExpandAncestors(cleanPath);
        if (cleanPath && cfgFilteredChildren(cleanPath).length > 0) {
          flowCfgExpandedNodes.add(cleanPath);
        }

        renderFlowCfgCurrentPath(cleanPath, node);
        renderFlowCfgTree();
        restoreFlowCfgTreeScroll(preservedTreeScrollTop);

        if (!cleanPath) {
          resetPrimaryCfgEditor(cfgFilteredChildren('').length > 0
            ? 'Sélectionnez une branche dans l\'arborescence.'
            : 'Aucune branche disponible.');
          return;
        }

        if (node && node.hasExact) {
          await chargerFlowCfgModule(storePath || cleanPath);
          return;
        }

        const childCount = cfgFilteredChildren(cleanPath).length;
        if (childCount > 0) {
          resetPrimaryCfgEditor('Branche ouverte. Sélectionnez une sous-branche ou un noeud configurable.');
        } else {
          resetPrimaryCfgEditor('Aucune variable configurable dans cette branche.');
        }
      } catch (err) {
        if (selection !== flowCfgLoadId) return;
        renderFlowCfgCurrentPath(cleanPath, null);
        renderFlowCfgTree();
        restoreFlowCfgTreeScroll(preservedTreeScrollTop);
        resetPrimaryCfgEditor('Chargement branche échoué: ' + err);
      } finally {
        endFlowCfgLoading({ tree: false, detail: true });
      }
    }

    function renderFlowCfgFieldsSkeleton() {
      flowCfgFields.innerHTML = '';
      for (let i = 0; i < 5; ++i) {
        const row = document.createElement('div');
        row.className = 'control-row control-row-skeleton';

        const labelWrap = document.createElement('div');
        labelWrap.className = 'control-label-wrap';
        labelWrap.appendChild(createSkeletonLine('', i % 2 === 0 ? 38 : 44));
        if (i % 2 === 0) {
          labelWrap.appendChild(createSkeletonLine('', 62));
        }
        row.appendChild(labelWrap);

        const inputSkel = document.createElement('div');
        if (i === 1) {
          inputSkel.className = 'control-switch-skeleton';
        } else {
          inputSkel.className = 'control-input-skeleton';
        }
        row.appendChild(inputSkel);
        flowCfgFields.appendChild(row);
      }
    }

    function beginFlowCfgLoading(statusText, options) {
      const opts = options || {};
      const loadTree = opts.tree !== false;
      const loadDetail = opts.detail !== false;

      if (loadTree) {
        flowCfgTreeLoadingDepth += 1;
        if (flowCfgTreeLoadingDepth === 1) {
          if (flowCfgTreePane) flowCfgTreePane.classList.add('is-loading');
          renderFlowCfgTreeSkeleton();
        }
      }
      if (loadDetail) {
        flowCfgDetailLoadingDepth += 1;
        if (flowCfgDetailLoadingDepth === 1) {
          if (flowCfgDetailPane) flowCfgDetailPane.classList.add('is-loading');
          renderFlowCfgFieldsSkeleton();
          flowCfgApplyBtn.disabled = true;
        }
      }
      if (loadTree || loadDetail) {
        flowCfgRefreshBtn.disabled = true;
        if (flowCfgResetBtn) flowCfgResetBtn.disabled = true;
      }
      if (statusText) {
        flowCfgStatus.textContent = statusText;
      }
    }

    function endFlowCfgLoading(options) {
      const opts = options || {};
      const loadTree = opts.tree !== false;
      const loadDetail = opts.detail !== false;

      if (loadTree && flowCfgTreeLoadingDepth > 0) {
        flowCfgTreeLoadingDepth -= 1;
        if (flowCfgTreeLoadingDepth === 0) {
          if (flowCfgTreePane) flowCfgTreePane.classList.remove('is-loading');
        }
      }
      if (loadDetail && flowCfgDetailLoadingDepth > 0) {
        flowCfgDetailLoadingDepth -= 1;
        if (flowCfgDetailLoadingDepth === 0) {
          if (flowCfgDetailPane) flowCfgDetailPane.classList.remove('is-loading');
        }
      }
      if (flowCfgTreeLoadingDepth === 0 && flowCfgDetailLoadingDepth === 0) {
        flowCfgRefreshBtn.disabled = false;
        if (flowCfgResetBtn) flowCfgResetBtn.disabled = false;
      }
    }

    function stopFlowCfgRetry() {
      if (!flowCfgRetryTimer) return;
      clearTimeout(flowCfgRetryTimer);
      flowCfgRetryTimer = null;
    }

    function scheduleFlowCfgRetry(delayMs) {
      stopFlowCfgRetry();
      flowCfgRetryTimer = setTimeout(() => {
        flowCfgRetryTimer = null;
        if (!isPageActive('page-control')) return;
        ensureFlowCfgLoaded(true).catch(() => {});
      }, delayMs);
    }

    function cfgDocKeyFromModuleName(moduleName) {
      const clean = nettoyerNomFlowCfg(moduleName);
      if (!clean) return '';
      return clean.toLowerCase().replace(/[^a-z0-9/_-]+/g, '').replace(/\/+/g, '/').replace(/^\/|\/$/g, '');
    }

    function cfgDocLocaleAssetUrl(locale) {
      const cleanLocale = normalizeWebUiLocale(locale);
      const base = '/api/cfgdoc/i18n?locale=' + encodeURIComponent(cleanLocale);
      return assetUrl(base);
    }

    async function loadCfgDocI18nBundle(locale, forceReload) {
      const cleanLocale = normalizeWebUiLocale(locale);
      if (!forceReload && flowCfgDocI18nLocale === cleanLocale && flowCfgDocI18nMap && Object.keys(flowCfgDocI18nMap).length > 0) {
        cfgI18nDebugLog('cfgdoc i18n cache hit', { locale: cleanLocale, entries: Object.keys(flowCfgDocI18nMap).length });
        return true;
      }
      if (!forceReload && flowCfgDocI18nPromise) {
        return flowCfgDocI18nPromise;
      }

      flowCfgDocI18nPromise = (async () => {
        try {
          const payload = await fetchConfigJson(cfgDocLocaleAssetUrl(cleanLocale),
            'traductions cfgdoc indisponibles', 10000);
          const source = payload && payload.translations && typeof payload.translations === 'object'
            ? payload.translations
            : payload;
          if (!source || typeof source !== 'object') return false;
          const mapped = {};
          Object.keys(source).forEach((rawKey) => {
            if (typeof source[rawKey] !== 'string') return;
            const key = String(rawKey || '').trim();
            if (!key) return;
            mapped[key] = source[rawKey];
          });
          flowCfgDocI18nLocale = cleanLocale;
          flowCfgDocI18nMap = mapped;
          cfgI18nDebugLog('cfgdoc i18n loaded', {
            locale: cleanLocale,
            entries: Object.keys(mapped).length,
            sampleWifiLabel: mapped['cfgdocs.wifi.enabled.label'] || null,
            sampleCfgmodLabel: mapped['cfgmods.network.wifi.label'] || null
          });
          return true;
        } catch (err) {
          cfgI18nDebugLog('cfgdoc i18n load failed', { locale: cleanLocale, error: String(err) });
          return false;
        } finally {
          flowCfgDocI18nPromise = null;
        }
      })();

      return flowCfgDocI18nPromise;
    }

    function cfgDocResolveLocalizedText(docLike, field) {
      if (!docLike || typeof docLike !== 'object') return '';
      const tokenField = field === 'label' ? 'label_i18n' : 'help_i18n';
      const legacyTokenField = field === 'label' ? 'label_t' : 'help_t';
      const fallback = typeof docLike[field] === 'string' ? docLike[field] : '';
      const token = typeof docLike[tokenField] === 'string' && docLike[tokenField].trim()
        ? docLike[tokenField]
        : (typeof docLike[legacyTokenField] === 'string' && docLike[legacyTokenField].trim()
          ? docLike[legacyTokenField]
          : '');
      if (!token) return fallback;
      return cfgDocTr(token, fallback);
    }

    function cfgDocApplyLocalizedText(docLike) {
      if (!docLike || typeof docLike !== 'object') return docLike;
      const out = Object.assign({}, docLike);
      const nextLabel = cfgDocResolveLocalizedText(out, 'label');
      const nextHelp = cfgDocResolveLocalizedText(out, 'help');
      if (nextLabel) out.label = nextLabel;
      if (nextHelp) out.help = nextHelp;
      return out;
    }

    function cfgDocApplyLocalizedEnumOptions(options) {
      if (!Array.isArray(options)) return options;
      return options.map((entry) => cfgDocApplyLocalizedText(entry));
    }

    async function refreshCfgDocLocaleRuntime(forceReload) {
      if (!flowCfgDocsLoaded) return;
      cfgI18nDebugLog('refreshCfgDocLocaleRuntime start', {
        locale: webUiLocale,
        forceReload: !!forceReload,
        activePage: getActivePageId()
      });
      const loaded = await loadCfgDocI18nBundle(webUiLocale, !!forceReload);
      if (!loaded) return;
      if (!isPageActive('page-control')) return;
      try {
        await ensureCfgDocsForModule(flowCfgCurrentModule);
        if (flowCfgCurrentPdmExtension && flowCfgCurrentPdmExtension.module) {
          await ensureCfgDocsForModule(flowCfgCurrentPdmExtension.module);
        }
        for (const section of flowCfgPoolSections) {
          await ensureCfgDocsForModule(section.module);
        }
      } catch (err) {
      }
      renderFlowCfgTree();
      renderFlowCfgCurrentPath(currentCfgTreePath(), cfgNodeForPath(currentCfgTreePath()));
      if (flowCfgCurrentModule && flowCfgCurrentData && typeof flowCfgCurrentData === 'object') {
        renderFlowCfgFieldsWithExtensions(flowCfgCurrentData);
      }
      cfgI18nDebugLog('refreshCfgDocLocaleRuntime done', {
        locale: webUiLocale,
        flowModule: flowCfgCurrentModule
      });
    }

    async function loadCfgDocIndex() {
      if (flowCfgDocIndex) return flowCfgDocIndex;
      if (flowCfgDocIndexUnavailable) throw new Error('cfgdoc_index_unavailable');
      if (flowCfgDocIndexPromise) return flowCfgDocIndexPromise;

      flowCfgDocIndexPromise = (async () => {
        try {
          const data = await fetchConfigJson('/api/cfgdoc/index',
            'index de documentation indisponible', 10000);
          const docs = (data && data.docs && typeof data.docs === 'object') ? data.docs : {};
          const meta = (data && data.meta && typeof data.meta === 'object')
            ? data.meta
            : ((data && data._meta && typeof data._meta === 'object') ? data._meta : {});
          const modules = (data && data.modules && typeof data.modules === 'object') ? data.modules : {};
          flowCfgDocIndex = { docs: docs, meta: meta, modules: modules };
          flowCfgDocIndexUnavailable = false;
          return flowCfgDocIndex;
        } catch (err) {
          flowCfgDocIndexUnavailable = true;
          throw err;
        }
      })().finally(() => {
        flowCfgDocIndexPromise = null;
      });

      return flowCfgDocIndexPromise;
    }

    async function getCfgDocForModule(moduleName) {
      const moduleKey = cfgDocKeyFromModuleName(moduleName);
      const cacheKey = moduleKey || '__root';
      if (flowCfgDocModuleCache.has(cacheKey)) {
        return flowCfgDocModuleCache.get(cacheKey);
      }
      if (flowCfgDocModuleLoadPromises.has(cacheKey)) {
        return flowCfgDocModuleLoadPromises.get(cacheKey);
      }

      const loadPromise = (async () => {
        try {
          const index = await loadCfgDocIndex();
          const relativePath = (index && index.modules && typeof index.modules[cacheKey] === 'string')
            ? String(index.modules[cacheKey]).trim()
            : '';
          if (!relativePath) return null;
          const payload = await fetchConfigJson(
            '/api/cfgdoc/module?name=' + encodeURIComponent(cacheKey),
            'documentation indisponible pour ' + cacheKey
          );
          const docs = (payload && payload.docs && typeof payload.docs === 'object') ? payload.docs : {};
          const meta = (payload && payload.meta && typeof payload.meta === 'object')
            ? payload.meta
            : ((payload && payload._meta && typeof payload._meta === 'object') ? payload._meta : {});
          const normalized = normalizeDocSource({ docs: docs, meta: meta });
          flowCfgDocModuleCache.set(cacheKey, normalized);
          return normalized;
        } catch (err) {
          return null;
        }
      })().finally(() => {
        flowCfgDocModuleLoadPromises.delete(cacheKey);
      });

      flowCfgDocModuleLoadPromises.set(cacheKey, loadPromise);
      return loadPromise;
    }

    async function ensureCfgDocsForModule(moduleName) {
      await Promise.all([loadCfgDocI18nBundle(webUiLocale, false),
        getCfgDocForModule(moduleName), getCfgDocForModule(cfgDocWildcardModuleKey)]);
      const baseSources = [];
      if (flowCfgDocIndex) {
        const idxSource = normalizeDocSource({ docs: flowCfgDocIndex.docs || {}, meta: flowCfgDocIndex.meta || {} });
        if (idxSource) baseSources.push(idxSource);
      }
      for (const source of flowCfgDocModuleCache.values()) {
        const normalized = normalizeDocSource(source);
        if (normalized) baseSources.push(normalized);
      }
      cfgDocSources = baseSources;
      chargerCfgTreeMetaDepuisDocs();
    }

    async function chargerFlowCfgDocs() {
      flowCfgDocsLoaded = true;
      try {
        await ensureCfgDocsForModule('');
      } catch (err) {
        cfgDocSources = [];
        cfgTreeAliases = [];
        cfgTreeVirtualBranches = [];
        cfgTreeHiddenBranches = [];
      }
    }

    function normalizeDocSource(source) {
      if (!source || typeof source !== 'object') return null;
      const docs = (source.docs && typeof source.docs === 'object') ? source.docs : {};
      const meta = (source.meta && typeof source.meta === 'object')
        ? source.meta
        : ((source._meta && typeof source._meta === 'object') ? source._meta : {});
      return { docs: docs, meta: meta };
    }

    function chargerCfgTreeMetaDepuisDocs() {
      const aliases = [];
      const virtualBranches = [];
      const hiddenBranches = new Set();
      const seenAliasKeys = new Set();
      const seenBranchKeys = new Set();

      for (const src of cfgDocSources) {
        const normalized = normalizeDocSource(src);
        if (!normalized || !normalized.meta) continue;
        const hidden = Array.isArray(normalized.meta.cfg_tree_hidden_branches)
          ? normalized.meta.cfg_tree_hidden_branches : [];
        hidden.forEach((value) => {
          const path = nettoyerNomFlowCfg(value);
          if (path) hiddenBranches.add(path);
        });

        const aliasEntries = Array.isArray(normalized.meta.cfg_tree_aliases)
          ? normalized.meta.cfg_tree_aliases
          : [];
        aliasEntries.forEach((entry) => {
          const display = nettoyerNomFlowCfg(entry && entry.display);
          const store = nettoyerNomFlowCfg(entry && entry.store);
          if (!display || !store) return;
          const key = display + '->' + store;
          if (seenAliasKeys.has(key)) return;
          seenAliasKeys.add(key);
          aliases.push({ display: display, store: store });
        });

        const branchEntries = Array.isArray(normalized.meta.cfg_tree_virtual_branches)
          ? normalized.meta.cfg_tree_virtual_branches
          : [];
        branchEntries.forEach((entry) => {
          const display = nettoyerNomFlowCfg(entry && entry.display);
          if (!display || seenBranchKeys.has(display)) return;
          const children = Array.isArray(entry && entry.children)
            ? entry.children.map((child) => nettoyerNomFlowCfg(child)).filter((child) => child.length > 0)
            : [];
          seenBranchKeys.add(display);
          virtualBranches.push({ display: display, children: children });
        });
      }

      cfgTreeAliases = aliases;
      cfgTreeVirtualBranches = virtualBranches;
      cfgTreeHiddenBranches = Array.from(hiddenBranches);
    }

    function resolveEnumOptions(enumSetName, sources) {
      const setName = String(enumSetName || '').trim();
      if (!setName) return null;
      for (const src of sources) {
        const normalized = normalizeDocSource(src);
        if (!normalized) continue;
        const enumSets = (normalized.meta && normalized.meta.enum_sets &&
          typeof normalized.meta.enum_sets === 'object')
          ? normalized.meta.enum_sets
          : null;
        if (enumSets && Array.isArray(enumSets[setName])) {
          return enumSets[setName];
        }
      }
      return null;
    }

    function enrichResolvedDoc(doc, sources) {
      if (!doc || typeof doc !== 'object') return null;
      const resolved = cfgDocApplyLocalizedText(doc);
      const enumSetName = (typeof resolved.enum_set === 'string') ? resolved.enum_set.trim() : '';
      const enumOptions = resolveEnumOptions(enumSetName, sources);
      if (enumSetName && Array.isArray(enumOptions)) {
        resolved._enumOptions = cfgDocApplyLocalizedEnumOptions(enumOptions);
      }
      return resolved;
    }

    function poolLogicDeviceSlotRef(slot) {
      const n = Number.parseInt(slot, 10);
      if (!Number.isFinite(n) || n < 0 || n >= 24) return '';
      return 'd' + String(n).padStart(2, '0');
    }

    function poolLogicDeviceIoOutputModule(slot) {
      const ref = poolLogicDeviceSlotRef(slot);
      return ref ? ('io/output/' + ref) : '';
    }

    function isPoolLogicDeviceSlotField(moduleName, key, doc) {
      const cleanModule = nettoyerNomFlowCfg(moduleName).toLowerCase();
      const cleanKey = String(key || '').trim().toLowerCase();
      if (cleanModule !== 'poollogic/devices') return false;
      if (!cleanKey.endsWith('_slot')) return false;
      return !doc || String(doc.enum_set || '').trim() === 'poollogic_device_slot';
    }

    function poolLogicDeviceDisplayName(slot) {
      const n = Number.parseInt(slot, 10);
      if (!Number.isFinite(n)) return '';
      const ioName = typeof poolLogicDeviceIoOutputNames[n] === 'string'
        ? poolLogicDeviceIoOutputNames[n].trim()
        : '';
      return ioName || String(ioOutputPdmLabels[n] || '').trim();
    }

    function poolLogicDeviceSlotLabel(slot, fallback) {
      const n = Number.parseInt(slot, 10);
      const ref = poolLogicDeviceSlotRef(n);
      if (!ref) return String(fallback || slot);
      const baseName = poolLogicDeviceDisplayName(n);
      const suffix = baseName ? (' [' + baseName + ']') : '';
      return 'pd' + String(n) + ' - ' + ref + suffix;
    }

    function dynamicPoolLogicDeviceSlotOptions(enumOptions) {
      const byValue = {};
      if (Array.isArray(enumOptions)) {
        enumOptions.forEach((opt) => {
          if (!opt || typeof opt !== 'object') return;
          const value = Number.parseInt(opt.value, 10);
          if (Number.isFinite(value)) byValue[value] = opt;
        });
      }
      const out = [];
      for (let slot = 0; slot < 24; slot += 1) {
        const base = byValue[slot] ? Object.assign({}, byValue[slot]) : { value: slot };
        base.value = slot;
        base.label = poolLogicDeviceSlotLabel(slot, base.label);
        out.push(base);
      }
      return out;
    }

    function isTftSensorRuntimeUiDoc(doc) {
      return !!doc && String(doc.enum_set || '').trim() === 'tft_s3_dashboard_runtime_ui';
    }

    function dynamicTftRuntimeUiOptions(enumOptions) {
      if (!Array.isArray(enumOptions)) return enumOptions;
      const out = [];
      enumOptions.forEach((opt) => {
        const item = dataValueCatalog.find(value => value.id === opt.data_value_id ||
          (Array.isArray(value.runtime_ids) && value.runtime_ids.includes(Number(opt.value))));
        if ((Number.isInteger(opt.data_value_id) || item) &&
            (!item || item.available !== true || item.usable !== true)) return;
        if (Number.isInteger(opt.data_value_id) || item) {
          out.push(item ? Object.assign({}, opt, { label: item.name + (item.unit ? ' (' + item.unit + ')' : '') }) : opt);
          return;
        }
        out.push(opt);
      });
      return out;
    }

    // ---------- Derived values page ----------
    const derivedValueSlotCount = 5;
    const derivedValueAnalogMax = 20;
    const derivedValueDigitalMax = 12;
    const derivedValueCoefficientKeys = ['k0', 'k1', 'k2', 'k3'];
    const derivedValueSnapshotKeys = ['enabled', 'name', 'unit', 'precision', 'expr', 'aggregation', ...derivedValueCoefficientKeys];
    let derivedValuesState = null;
    let derivedCounterInputs = [];
    let dataValueCatalog = [];
    const dataValueIds = Object.freeze({ orp: 0, ph: 1, waterTemperature: 4, airTemperature: 5 });
    let dataExposureEdits = [];
    let dataIntroExpanded = false;
    const expandedDataGroups = new Set();
    const dataExposureFields = ['ha', 'history', 'usable'];
    function dataExposurePatch(entries) {
      const patch = {};
      entries.forEach(entry => {
        const changes = {};
        if (entry.ha !== entry.originalHa) changes.publish_ha = entry.ha;
        if (entry.history !== entry.originalHistory) changes.history = entry.history;
        if (entry.usable !== entry.originalUsable) changes.usable = entry.usable;
        if (Object.keys(changes).length) patch[entry.path] = changes;
      });
      return patch;
    }
    function dataEquipmentTitle(slot, catalog) {
      const code = 'D' + String(slot).padStart(2, '0');
      const output = catalog.find(item => item.reference === code.toLowerCase());
      let name = String(output?.name || '').trim();
      if (!name || name.toUpperCase() === code) {
        const uptime = catalog.find(item => item.reference === 'pd' + slot + '.uptime_day_s');
        const label = String(uptime?.name || '');
        name = label.includes(' · ') ? label.split(' · ')[0].trim() : '';
      }
      return name && name.toUpperCase() !== code ? code + ' — ' + name : code;
    }

    const dataEquipmentCategories = [
      { key: 'controls', title: 'États et commandes', fields: ['running', 'desired', 'forced', 'requested', 'observed'] },
      { key: 'durations', title: 'Temps de fonctionnement', fields: ['uptime_day_s', 'uptime_week_s', 'uptime_month_s', 'uptime_total_s'] },
      { key: 'tank', title: 'Cuve et consommation', fields: ['tank.remaining_l', 'tank.fill_percent'] },
      { key: 'safety', title: 'Sécurités et diagnostics', fields: ['interlock_state', 'block', 'driver_ready', 'driver_error', 'communication_degraded', 'quality'] },
      { key: 'telemetry', title: 'Télémétrie', fields: [] },
    ];
    // Cards placed right after "Données": calculated values, then optional I2C
    // sensors, the MCP23017 and the GPIO inputs, keyed by the hardware behind
    // the input (IO_BACKEND_* sent as io_backend), never by the displayed name.
    const dataValueKindDerived = 2; // DataValueKind::Derived (scripts/data_catalog.py)
    const dataIoBackendGroups = [
      { backend: 7, title: 'BME680/688' },
      { backend: 6, title: 'BMP280' },
      { backend: 5, title: 'SHT40' },
      { backend: 8, title: 'INA226' },
      { backend: 10, title: 'MCP23017' },
      { backend: 0, title: 'Entrées I0x', key: 'data.group.gpioInputs' }
    ];
    const dataGeneralGroups = [{ key: 'derived', title: 'Valeurs calculées', i18n: 'data.group.derived' }]
      .concat(dataIoBackendGroups.map(group => ({ key: 'io-' + group.backend, title: group.title, i18n: group.key })));

    function dataValueGroupKey(item) {
      if (Number.isInteger(item.equipment_slot)) return item.equipment_slot;
      if (Number(item.kind) === dataValueKindDerived) return 'derived';
      if (Number.isInteger(item.io_backend) && dataIoBackendGroups.some(group => group.backend === item.io_backend))
        return 'io-' + item.io_backend;
      return null;
    }

    function dataEquipmentSections(slot, items) {
      if (!Number.isInteger(slot)) return [{ items }];
      const remaining = new Map(items.map(item => [item.reference, item]));
      const output = 'd' + String(slot).padStart(2, '0');
      const references = new Map(items.map(item => [item.reference.slice(item.reference.indexOf('.') + 1), item.reference]));
      return dataEquipmentCategories.map(category => {
        const rows = [];
        if (category.key === 'controls' && remaining.has(output)) {
          rows.push(remaining.get(output));
          remaining.delete(output);
        }
        for (const field of category.fields) {
          const ref = references.get(field);
          if (remaining.has(ref)) rows.push(remaining.get(ref));
          remaining.delete(ref);
        }
        if (category.key === 'telemetry') rows.push(...remaining.values());
        return { title: tr('data.category.' + category.key, category.title), items: rows };
      }).filter(section => section.items.length);
    }

    async function loadDataValuesPage() {
      const status = document.getElementById('dataValuesStatus');
      const container = document.getElementById('dataValuesList');
      if (!status || !container) return;
      status.className = 'config-status';
      status.textContent = tr('data.loading', 'Chargement…');
      try {
        await loadDataValueCatalog();
        dataExposureEdits = [];
        container.replaceChildren();
        const entriesById = new Map();
        dataValueCatalog.forEach((item) => {
          const entry = {
            path: item.config_path,
            available: item.available === true,
            ha: item.configured_publish_ha === true,
            history: item.configured_history === true,
            usable: item.configured_usable === true,
            originalHa: item.configured_publish_ha === true,
            originalHistory: item.configured_history === true,
            originalUsable: item.configured_usable === true
          };
          dataExposureEdits.push(entry);
          entriesById.set(item.id, entry);
        });
        // Values without a measurement stay in their equipment group: their row
        // is greyed and shows "Indisponible", their exposure stays editable.
        const groups = new Map();
        dataValueCatalog.forEach((item) => {
          const key = dataValueGroupKey(item);
          if (!groups.has(key)) groups.set(key, []);
          groups.get(key).push(item);
        });
        const generalTitles = new Map(dataGeneralGroups.map(group =>
          [group.key, group.i18n ? tr(group.i18n, group.title) : group.title]));
        const orderedKeys = [null].concat(dataGeneralGroups.map(group => group.key))
          .concat([...groups.keys()].filter(Number.isInteger).sort((a, b) => a - b));
        orderedKeys.filter(key => groups.has(key)).forEach(key => {
          container.appendChild(buildDataValuesCard(groups.get(key), entriesById, {
            groupKey: key,
            title: key === null ? tr('data.sectionAvailable', 'Données')
              : (generalTitles.get(key) || dataEquipmentTitle(key, dataValueCatalog)),
            hint: tr('data.availableHint', 'Valeurs mesurées en direct')
          }));
        });
        renderDataValuesIntro();
        renderDataValuesChips();
        applyDataValuesFilter();
        updateDataValuesDirtyState();
        status.textContent = '';
      } catch (error) {
        status.className = 'config-status is-error';
        status.textContent = String(error);
      }
      bindDataValuesToolbar();
    }
    async function applyDataExposure() {
      const button = document.getElementById('dataValuesApply');
      const reload = document.getElementById('dataValuesReload');
      const status = document.getElementById('dataValuesStatus');
      const patch = dataExposurePatch(dataExposureEdits);
      if (!Object.keys(patch).length) {
        status.className = 'config-status';
        status.textContent = tr('data.noChanges', 'Aucune modification.');
        return;
      }
      if (button) button.disabled = true;
      if (reload) reload.disabled = true;
      const controls = document.querySelectorAll('#dataValuesList .data-values-cap');
      controls.forEach(control => { control.disabled = true; });
      try {
        const response = await fetchJsonResponse('/api/flowcfg/apply', createFormPostOptions({ patch: JSON.stringify(patch) }));
        if (!response.res.ok || !response.data || !response.data.ok) throw new Error(extractApiErrorMessage(response.data, tr('data.failed', 'Enregistrement échoué')));
        dataExposureEdits.forEach(entry => { entry.originalHa = entry.ha; entry.originalHistory = entry.history; entry.originalUsable = entry.usable; });
        status.className = 'config-status is-ok';
        status.textContent = tr('data.saved', 'Enregistré. Redémarrage requis pour appliquer les capacités des données.');
      } catch (error) {
        status.className = 'config-status is-error';
        status.textContent = String(error);
      }
      finally {
        if (reload) reload.disabled = false;
        controls.forEach(control => { control.disabled = false; });
        updateDataValuesDirtyState();
      }
    }

    const dataValueCapIcons = {
      ha: '<svg viewBox="0 0 24 24" aria-hidden="true"><path d="M4 11 12 4l8 7"/><path d="M6.5 10v9h11v-9"/></svg>',
      history: '<svg viewBox="0 0 24 24" aria-hidden="true"><circle cx="12" cy="12" r="8"/><path d="M12 7.5V12l3 2"/></svg>',
      usable: '<svg viewBox="0 0 24 24" aria-hidden="true"><rect x="3.5" y="5" width="17" height="12" rx="2"/><path d="M9 20h6M12 17v3"/></svg>'
    };

    function dataValueBulkLabel(field) {
      if (field === 'ha') return tr('data.enableAllHa', 'Tout exposer HA');
      if (field === 'history') return tr('data.enableAllHistory', 'Tout historiser');
      return tr('data.enableAllInterface', 'Tout rendre utilisable');
    }

    function dataValueFieldLabel(field) {
      if (field === 'ha') return tr('data.ha', 'Envoyé dans HA');
      if (field === 'history') return tr('data.history', 'Historisé');
      return tr('data.usable', 'Utilisable dans GUI, Web, TFT et valeurs calculées');
    }

    function dataValueOriginalField(entry, field) {
      if (field === 'ha') return entry.originalHa;
      if (field === 'history') return entry.originalHistory;
      return entry.originalUsable;
    }

    function formatDataValueDisplay(item) {
      if (item.available !== true) return null;
      const raw = item.value;
      if (raw === null || typeof raw === 'undefined') return null;
      if (typeof raw === 'number' && Number.isFinite(raw)) {
        const precision = Number(item.precision);
        return formatRuntimeFloatValue(raw, Number.isFinite(precision) && precision >= 0 ? precision : null);
      }
      return String(raw);
    }

    function dataValueStateBadge(item) {
      let tone = null;
      let label = null;
      if (item.pending_restart === true) { tone = 'is-restart'; label = tr('data.restart', 'Redémarrage requis'); }
      else if (item.estimated === true) { tone = 'is-live'; label = tr('data.estimated', 'Estimation'); }
      if (!tone) return null;
      const badge = document.createElement('span');
      badge.className = 'data-value-badge ' + tone;
      badge.textContent = label;
      return badge;
    }

    function buildDataValueCap(item, entry, field) {
      const button = document.createElement('button');
      button.type = 'button';
      button.className = 'data-values-cap';
      button.innerHTML = dataValueCapIcons[field];
      const label = dataValueFieldLabel(field);
      button.setAttribute('title', label);
      button.setAttribute('aria-label', item.name + ' — ' + label);
      const sync = () => {
        const on = entry[field] === true;
        button.classList.toggle('is-on', on);
        button.setAttribute('aria-pressed', String(on));
      };
      sync();
      button.addEventListener('click', () => {
        entry[field] = entry[field] !== true;
        sync();
        updateDataValuesDirtyState();
      });
      if (!entry.controls) entry.controls = {};
      entry.controls[field] = { setChecked: (value) => { entry[field] = value; sync(); } };
      return button;
    }

    function buildDataValueRow(item, entry) {
      const row = document.createElement('tr');
      if (item.available !== true) row.className = 'is-unavailable';
      row.dataset.search = (String(item.name) + ' ' + String(item.reference)).toLowerCase();

      const nameCell = document.createElement('td');
      nameCell.className = 'data-value-name-cell';
      const nameWrap = document.createElement('div');
      nameWrap.className = 'data-value-name';
      const dot = document.createElement('span');
      dot.className = 'data-values-dot' + (item.available === true ? ' is-ok' : '');
      dot.setAttribute('aria-hidden', 'true');
      nameWrap.appendChild(dot);
      const texts = document.createElement('span');
      texts.className = 'data-value-name-texts';
      const nameText = document.createElement('span');
      nameText.className = 'data-value-name-text';
      nameText.textContent = item.name;
      const refText = document.createElement('span');
      refText.className = 'data-value-name-ref';
      refText.textContent = item.reference;
      texts.appendChild(nameText);
      texts.appendChild(refText);
      nameWrap.appendChild(texts);
      nameCell.appendChild(nameWrap);
      row.appendChild(nameCell);

      const valueCell = document.createElement('td');
      valueCell.className = 'data-value-value-cell';
      const display = formatDataValueDisplay(item);
      if (display === null) {
        const unavailable = document.createElement('span');
        unavailable.className = 'data-value-unavailable';
        unavailable.textContent = tr('data.unavailable', 'Indisponible');
        valueCell.appendChild(unavailable);
      } else {
        const figure = document.createElement('span');
        figure.className = 'data-value-figure';
        const number = document.createElement('span');
        number.className = 'data-value-number';
        number.textContent = display;
        figure.appendChild(number);
        if (item.unit) {
          const unit = document.createElement('span');
          unit.className = 'data-value-unit';
          unit.textContent = item.unit;
          figure.appendChild(unit);
        }
        valueCell.appendChild(figure);
      }
      row.appendChild(valueCell);

      const capsCell = document.createElement('td');
      capsCell.className = 'data-value-caps-cell';
      const caps = document.createElement('span');
      caps.className = 'data-values-caps';
      dataExposureFields.forEach((field) => caps.appendChild(buildDataValueCap(item, entry, field)));
      if (item.defined === true && item.kind !== 5 && item.kind !== 7) {
        const displayButton = document.createElement('button');
        displayButton.type = 'button';
        displayButton.className = 'data-values-display-button';
        displayButton.textContent = tr('data.display', 'Affichage');
        displayButton.setAttribute('aria-label', tr('data.displayFor', 'Plage d’affichage pour') + ' ' + item.name);
        displayButton.addEventListener('click', () => openDataDisplayDialog(item));
        caps.appendChild(displayButton);
      }
      capsCell.appendChild(caps);
      row.appendChild(capsCell);

      const stateCell = document.createElement('td');
      stateCell.className = 'data-value-state-cell';
      const badge = dataValueStateBadge(item);
      if (badge) stateCell.appendChild(badge);
      row.appendChild(stateCell);
      return row;
    }

    function openDataDisplayDialog(item) {
      const currentItem = dataValueCatalog.find(value => Number(value.id) === Number(item.id)) || item;
      let dialog = document.getElementById('dataDisplayDialog');
      if (!dialog) {
        dialog = document.createElement('dialog');
        dialog.id = 'dataDisplayDialog';
        dialog.className = 'history-dialog data-display-dialog';
        dialog.innerHTML = '<form method="dialog"><div class="history-dialog-head"><h2 id="dataDisplayTitle"></h2><button id="dataDisplayCancel" class="btn-tonal btn-icon-only" type="button" aria-label="Fermer">×</button></div>' +
          '<label><span>' + tr('data.displayMode', 'Plage') + '</span><select id="dataDisplayMode"><option value="default">' + tr('data.displayDefault', 'Valeur par défaut') + '</option><option value="custom">' + tr('data.displayCustom', 'Personnalisée') + '</option><option value="none">' + tr('data.displayNone', 'Aucune plage') + '</option></select></label>' +
          '<div id="dataDisplayCustomFields"><label><span>' + tr('data.displayMin', 'Minimum') + '</span><input id="dataDisplayMin" type="number" step="any" required></label><label><span>' + tr('data.displayMax', 'Maximum') + '</span><input id="dataDisplayMax" type="number" step="any" required></label><span id="dataDisplayUnit"></span></div>' +
          '<p id="dataDisplayError" role="alert"></p><div class="btn-row"><button id="dataDisplaySave" class="btn-primary" type="button">' + tr('data.save', 'Enregistrer') + '</button></div></form>';
        document.body.appendChild(dialog);
        dialog.querySelector('#dataDisplayCancel').addEventListener('click', () => dialog.close('cancel'));
        dialog.querySelector('#dataDisplayMode').addEventListener('change', () => {
          dialog.querySelector('#dataDisplayCustomFields').hidden = dialog.querySelector('#dataDisplayMode').value !== 'custom';
        });
        ['#dataDisplayMin', '#dataDisplayMax'].forEach((selector) => {
          dialog.querySelector(selector).addEventListener('input', () => {
            dialog.querySelector('#dataDisplayMode').value = 'custom';
            dialog.querySelector('#dataDisplayCustomFields').hidden = false;
          });
        });
        dialog.querySelector('#dataDisplaySave').addEventListener('click', async () => {
          const error = dialog.querySelector('#dataDisplayError');
          error.textContent = '';
          const mode = dialog.querySelector('#dataDisplayMode').value;
          const min = Number(dialog.querySelector('#dataDisplayMin').value);
          const max = Number(dialog.querySelector('#dataDisplayMax').value);
          if (mode === 'custom' && (!Number.isFinite(min) || !Number.isFinite(max) || min >= max)) {
            error.textContent = tr('data.displayInvalid', 'Saisissez deux nombres finis avec un minimum inférieur au maximum.');
            return;
          }
          const fields = { id: String(dialog.dataset.valueId), mode };
          if (mode === 'custom') { fields.min = String(min); fields.max = String(max); }
          const button = dialog.querySelector('#dataDisplaySave');
          button.disabled = true;
          try {
            const response = await fetchJsonResponse('/api/data/display', createFormPostOptions(fields));
            if (!response.res.ok || !response.data || response.data.ok !== true) {
              const messages = { invalid_range: tr('data.displayInvalid', 'Plage invalide.'), persistence_failed: tr('data.displayStorageFailed', 'La sauvegarde a échoué.') };
              throw new Error(messages[response.data && response.data.error] || tr('data.displayStorageFailed', 'La sauvegarde a échoué.'));
            }
            const saved = dataValueCatalog.find(value => Number(value.id) === Number(dialog.dataset.valueId));
            if (saved) {
              saved.has_display_range = mode === 'custom' || (mode === 'default' && saved.default_has_display_range === true);
              saved.display_min = mode === 'custom' ? min : (mode === 'default' ? saved.default_display_min : null);
              saved.display_max = mode === 'custom' ? max : (mode === 'default' ? saved.default_display_max : null);
            }
            dialog.close();
            const status = document.getElementById('dataValuesStatus');
            status.className = 'config-status is-ok';
            status.textContent = tr('data.displaySaved', 'Plage d’affichage enregistrée.');
            const historySelect = document.getElementById('historyValueId');
            if (historySelect && Number(historySelect.value) === Number(dialog.dataset.valueId)) loadHistory(true);
            if (poolMeasureDomainState.sondes) loadPoolMeasureDomain('sondes', true);
            refreshDashboardMeasureDomains(true);
            renderDashboardGauges();
          } catch (saveError) {
            error.textContent = String(saveError);
          } finally {
            button.disabled = false;
          }
        });
      }
      dialog.dataset.valueId = String(currentItem.id);
      dialog.querySelector('#dataDisplayTitle').textContent = tr('data.displayFor', 'Affichage pour') + ' ' + currentItem.name;
      dialog.querySelector('#dataDisplayUnit').textContent = currentItem.unit || '';
      const hasDefault = currentItem.default_has_display_range === true;
      dialog.querySelector('#dataDisplayMode option[value="default"]').textContent = hasDefault
        ? tr('data.displayDefault', 'Plage par défaut')
        : tr('data.displayNoDefault', 'Défaut : aucune plage');
      const currentDefault = currentItem.has_display_range === hasDefault && (!hasDefault ||
        (Number(currentItem.display_min) === Number(currentItem.default_display_min) && Number(currentItem.display_max) === Number(currentItem.default_display_max)));
      const mode = currentDefault ? 'default' : (currentItem.has_display_range ? 'custom' : (hasDefault ? 'none' : 'default'));
      dialog.querySelector('#dataDisplayMode').value = mode;
      dialog.querySelector('#dataDisplayMin').value = currentItem.has_display_range ? currentItem.display_min : (hasDefault ? currentItem.default_display_min : '');
      dialog.querySelector('#dataDisplayMax').value = currentItem.has_display_range ? currentItem.display_max : (hasDefault ? currentItem.default_display_max : '');
      dialog.querySelector('#dataDisplayCustomFields').hidden = mode !== 'custom';
      dialog.querySelector('#dataDisplayError').textContent = '';
      dialog.showModal();
    }

    function buildDataValuesCard(items, entriesById, options) {
      const card = document.createElement('section');
      if (options.groupKey != null) card.dataset.equipmentTitle = options.title.toLowerCase();
      card.className = 'data-values-card';

      const head = document.createElement('div');
      head.className = 'data-values-card-head';
      let collapseButton = null;
      let collapseGlyph = null;
      if (options.groupKey != null) {
        collapseButton = document.createElement('button');
        collapseButton.type = 'button';
        collapseButton.className = 'data-values-collapse-btn';
        collapseButton.setAttribute('aria-label', options.title);
        collapseGlyph = document.createElement('span');
        collapseGlyph.className = 'data-values-collapse-glyph';
        collapseButton.appendChild(collapseGlyph);
        head.appendChild(collapseButton);
      }
      const title = document.createElement('h2');
      title.textContent = options.title;
      head.appendChild(title);
      const count = document.createElement('span');
      count.className = 'data-values-card-count';
      count.textContent = String(items.length);
      head.appendChild(count);
      const spacer = document.createElement('span');
      spacer.className = 'data-values-card-spacer';
      head.appendChild(spacer);
      const hint = document.createElement('span');
      hint.className = 'data-values-card-hint';
      hint.textContent = options.hint;
      head.appendChild(hint);
      card.appendChild(head);

      const wrap = document.createElement('div');
      wrap.className = 'data-values-table-wrap';
      const table = document.createElement('table');
      table.className = 'data-values-table';
      const thead = document.createElement('thead');
      const headRow = document.createElement('tr');
      const nameTh = document.createElement('th');
      nameTh.textContent = tr('data.name', 'Donnée');
      headRow.appendChild(nameTh);
      const valueTh = document.createElement('th');
      valueTh.textContent = tr('data.value', 'Valeur');
      headRow.appendChild(valueTh);
      const capsTh = document.createElement('th');
      capsTh.className = 'data-values-col-caps';
      const capsHead = document.createElement('div');
      capsHead.className = 'data-values-caps-head';
      const capsLabel = document.createElement('span');
      capsLabel.className = 'data-values-caps-label';
      capsLabel.textContent = tr('data.colDiffusion', 'Diffusion');
      capsHead.appendChild(capsLabel);
      const capsAll = document.createElement('span');
      capsAll.className = 'data-values-caps';
      dataExposureFields.forEach((field) => {
        const button = document.createElement('button');
        button.type = 'button';
        button.className = 'data-values-cap-all';
        button.innerHTML = dataValueCapIcons[field];
        button.setAttribute('title', dataValueBulkLabel(field));
        button.setAttribute('aria-label', dataValueBulkLabel(field));
        button.addEventListener('click', () => setDataValuesExposureAll(field, true));
        capsAll.appendChild(button);
      });
      capsHead.appendChild(capsAll);
      capsTh.appendChild(capsHead);
      headRow.appendChild(capsTh);
      const stateTh = document.createElement('th');
      stateTh.textContent = tr('data.state', 'État');
      headRow.appendChild(stateTh);
      thead.appendChild(headRow);
      table.appendChild(thead);
      for (const section of dataEquipmentSections(options.groupKey, items)) {
        const tbody = table.createTBody();
        if (section.title) {
          const label = document.createElement('th');
          label.scope = 'rowgroup';
          label.colSpan = 4;
          label.textContent = section.title;
          tbody.insertRow().appendChild(label);
        }
        section.items.forEach(item => tbody.appendChild(buildDataValueRow(item, entriesById.get(item.id))));
      }
      wrap.appendChild(table);
      card.appendChild(wrap);

      if (collapseButton) {
        const applyCollapsed = (collapsed) => {
          wrap.hidden = collapsed;
          collapseGlyph.textContent = collapsed ? '+' : '-';
          collapseButton.setAttribute('aria-expanded', collapsed ? 'false' : 'true');
        };
        const key = options.groupKey;
        card.showMatches = searching => applyCollapsed(!searching && !expandedDataGroups.has(key));
        card.showMatches(false);
        head.addEventListener('click', () => {
          if (wrap.hidden) expandedDataGroups.add(key);
          else expandedDataGroups.delete(key);
          applyCollapsed(!wrap.hidden);
        });
      }
      return card;
    }

    function renderDataValuesChips() {
      const host = document.getElementById('dataValuesChips');
      if (!host) return;
      host.replaceChildren();
      const available = dataExposureEdits.filter((entry) => entry.available === true).length;
      const unavailable = dataExposureEdits.length - available;
      const countExposed = (field) => dataExposureEdits.filter((entry) => entry.available === true && entry[field] === true).length;
      const chips = [
        { label: tr('data.chipAvailable', 'disponibles'), value: available, tone: 'is-ok' },
        { label: tr('data.chipUnavailable', 'indisponibles'), value: unavailable, tone: 'is-warn' },
        { label: tr('data.chipHa', 'exposées HA'), value: countExposed('ha'), tone: '' },
        { label: tr('data.chipHistory', 'historisées'), value: countExposed('history'), tone: '' },
        { label: tr('data.chipInterface', 'utilisables'), value: countExposed('usable'), tone: '' }
      ];
      chips.forEach((chip) => {
        const node = document.createElement('span');
        node.className = 'data-values-chip' + (chip.tone ? ' ' + chip.tone : '');
        const dot = document.createElement('span');
        dot.className = 'data-values-chip-dot';
        const value = document.createElement('b');
        value.textContent = String(chip.value);
        const label = document.createElement('span');
        label.textContent = chip.label;
        node.appendChild(dot);
        node.appendChild(value);
        node.appendChild(label);
        host.appendChild(node);
      });
    }

    function renderDataValuesIntro() {
      const host = document.getElementById('dataValuesIntro');
      if (!host) return;
      host.replaceChildren();
      const toggle = document.createElement('button');
      toggle.type = 'button';
      toggle.className = 'derived-intro-toggle';
      toggle.setAttribute('aria-expanded', dataIntroExpanded ? 'true' : 'false');
      const chevron = document.createElement('span');
      chevron.className = 'derived-intro-chevron' + (dataIntroExpanded ? ' is-open' : '');
      chevron.innerHTML = '<svg viewBox="0 0 24 24" aria-hidden="true"><path d="M6 9l6 6 6-6"/></svg>';
      const label = document.createElement('span');
      label.textContent = dataIntroExpanded
        ? tr('data.introLess', 'Masquer les détails')
        : tr('data.introMore', 'Comprendre l’exposition & le redémarrage');
      toggle.appendChild(chevron);
      toggle.appendChild(label);
      host.appendChild(toggle);

      const details = document.createElement('div');
      details.className = 'derived-intro-details';
      details.hidden = !dataIntroExpanded;
      const scope = document.createElement('p');
      scope.className = 'derived-intro-lead';
      scope.textContent = tr('data.introScope', 'Home Assistant publie la donnée, l’historique l’enregistre et l’interface la rend sélectionnable dans les champs TFT/Web et les formules. Les trois réglages sont indépendants.');
      details.appendChild(scope);
      const list = document.createElement('ul');
      list.className = 'derived-intro-list';
      [tr('data.introRestart', 'Les changements d’exposition prennent effet après redémarrage.'),
       tr('data.introMigration', 'Pour remplacer un ancien montage IOSlot → valeur calculée, sélectionnez la donnée d’origine dans vos champs puis désactivez ici les publications intermédiaires inutiles.')].forEach((text) => {
        const listItem = document.createElement('li');
        listItem.textContent = text;
        list.appendChild(listItem);
      });
      details.appendChild(list);
      host.appendChild(details);

      toggle.addEventListener('click', () => {
        dataIntroExpanded = !dataIntroExpanded;
        details.hidden = !dataIntroExpanded;
        toggle.setAttribute('aria-expanded', dataIntroExpanded ? 'true' : 'false');
        chevron.classList.toggle('is-open', dataIntroExpanded);
        label.textContent = dataIntroExpanded
          ? tr('data.introLess', 'Masquer les détails')
          : tr('data.introMore', 'Comprendre l’exposition & le redémarrage');
      });
    }

    function applyDataValuesFilter() {
      const search = document.getElementById('dataValuesSearch');
      const query = search ? String(search.value || '').trim().toLowerCase() : '';
      document.querySelectorAll('#dataValuesList .data-values-card').forEach((card) => {
        const groupMatch = card.dataset.equipmentTitle?.includes(query);
        let visible = 0;
        card.querySelectorAll('tbody tr[data-search]').forEach((row) => {
          const match = groupMatch || query.length === 0 || String(row.dataset.search || '').indexOf(query) !== -1;
          row.hidden = !match;
          if (match) visible += 1;
        });
        card.querySelectorAll('tbody').forEach(body => {
          body.hidden = !body.querySelector('tr[data-search]:not([hidden])');
        });
        card.hidden = visible === 0;
        card.querySelector('.data-values-card-count').textContent = String(visible);
        if (card.showMatches) card.showMatches(query.length > 0 && visible > 0);
      });
    }

    function dataValuesDirtyCount() {
      let count = 0;
      dataExposureEdits.forEach((entry) => {
        dataExposureFields.forEach((field) => {
          if (entry[field] !== dataValueOriginalField(entry, field)) count += 1;
        });
      });
      return count;
    }

    function updateDataValuesDirtyState() {
      const dirty = document.getElementById('dataValuesDirty');
      const apply = document.getElementById('dataValuesApply');
      const count = dataValuesDirtyCount();
      if (dirty) {
        dirty.hidden = count === 0;
        dirty.textContent = count > 0
          ? count + ' ' + tr(count > 1 ? 'data.changesMany' : 'data.changesOne',
                              count > 1 ? 'modifications non enregistrées' : 'modification non enregistrée')
          : '';
      }
      if (apply) apply.disabled = count === 0;
      renderDataValuesChips();
    }

    function setDataValuesExposureAll(field, value) {
      dataExposureEdits.forEach((entry) => {
        entry[field] = value;
        if (entry.controls && entry.controls[field]) entry.controls[field].setChecked(value);
      });
      updateDataValuesDirtyState();
    }

    function bindDataValuesToolbar() {
      const search = document.getElementById('dataValuesSearch');
      if (search) search.oninput = applyDataValuesFilter;
      const reload = document.getElementById('dataValuesReload');
      if (reload) reload.onclick = loadDataValuesPage;
      const apply = document.getElementById('dataValuesApply');
      if (apply) apply.onclick = applyDataExposure;
    }

    async function loadDataValueCatalog() {
      const response = await fetchJsonResponse('/api/data/values', { cache: 'no-store' });
      if (!response.res.ok || !response.data || !Array.isArray(response.data.values)) throw new Error(tr('data.catalogUnavailable', 'Catalogue des données indisponible'));
      dataValueCatalog = response.data.values;
    }
    function dataReferenceUsable(reference) {
      const item = dataValueCatalog.find(value => value.reference === reference);
      return !!item && item.available === true && item.usable === true;
    }
    const derivedEntityNames = {};
    let derivedIntroExpanded = false;

    function derivedValueModuleName(slot) {
      return 'io/value/v' + String(slot).padStart(2, '0');
    }

    function derivedValueNormalizeNumber(value) {
      const text = String(value ?? '').trim();
      if (!/^[+-]?(?:\d+(?:\.\d*)?|\.\d+)(?:[eE][+-]?\d+)?$/.test(text) || !Number.isFinite(Number(text))) {
        throw new Error(tr('derived.invalidNumber', 'Nombre décimal invalide (utilisez un point).'));
      }
      return Number(text);
    }

    function derivedValueEntryFromData(slot, data) {
      const source = data && typeof data === 'object' ? data : {};
      const aggregation = Number(source.aggregation);
      return {
        slot: slot,
        enabled: source.enabled === true,
        name: typeof source.name === 'string' ? source.name : '',
        unit: typeof source.unit === 'string' ? source.unit : '',
        precision: Number.isInteger(Number(source.precision)) ? Number(source.precision) : 1,
        expr: typeof source.expr === 'string' && source.expr.length > 0 ? source.expr : '0',
        aggregation: Number.isInteger(aggregation) && aggregation >= 0 && aggregation <= 2 ? aggregation : 0,
        k0: derivedValueNormalizeNumber(source.k0),
        k1: derivedValueNormalizeNumber(source.k1),
        k2: derivedValueNormalizeNumber(source.k2),
        k3: derivedValueNormalizeNumber(source.k3),
        original: null,
        elements: null
      };
    }

    function derivedValueSnapshot(entry) {
      return {
        enabled: entry.enabled === true,
        name: String(entry.name || ''),
        unit: String(entry.unit || ''),
        precision: Number(entry.precision),
        expr: String(entry.expr ?? ''),
        aggregation: Number(entry.aggregation) || 0,
        k0: String(entry.k0),
        k1: String(entry.k1),
        k2: String(entry.k2),
        k3: String(entry.k3)
      };
    }

    function derivedValueChangedKeys(entry) {
      if (!entry || !entry.original) return [];
      const current = derivedValueSnapshot(entry);
      return derivedValueSnapshotKeys.filter((key) => current[key] !== entry.original[key]);
    }

    function derivedValueAggregationOptions() {
      return [
        { value: 0, label: tr('derived.agg.gauge', 'Jauge') },
        { value: 1, label: tr('derived.agg.rate', 'Taux') },
        { value: 2, label: tr('derived.agg.counter', 'Compteur') }
      ];
    }

    function derivedValuesSetStatus(message, tone) {
      const status = document.getElementById('derivedValuesStatus');
      if (!status) return;
      status.textContent = String(message || '');
      status.classList.remove('is-ok', 'is-error', 'is-busy');
      if (tone === 'ok') status.classList.add('is-ok');
      else if (tone === 'error') status.classList.add('is-error');
      else if (tone === 'busy') status.classList.add('is-busy');
    }

    function derivedValueInsertText(input, text) {
      if (!input || typeof text !== 'string') return;
      const value = input.value || '';
      const start = typeof input.selectionStart === 'number' ? input.selectionStart : value.length;
      const end = typeof input.selectionEnd === 'number' ? input.selectionEnd : value.length;
      input.value = value.slice(0, start) + text + value.slice(end);
      const caret = start + text.length;
      input.focus();
      if (typeof input.setSelectionRange === 'function') input.setSelectionRange(caret, caret);
      input.dispatchEvent(new Event('input', { bubbles: true }));
    }

    // A token shows the canonical reference (inserted in the formula) and, when
    // known, the entity name as a permanent caption underneath. No hover needed,
    // so it works identically on desktop and touch devices.
    function derivedValueAppendTokenContent(token, reference, name) {
      const refEl = document.createElement('span');
      refEl.className = 'derived-token-ref';
      refEl.textContent = reference;
      token.appendChild(refEl);
      const label = String(name || '').trim();
      if (label) {
        token.classList.add('has-name');
        const nameEl = document.createElement('span');
        nameEl.className = 'derived-token-name';
        nameEl.textContent = label;
        token.appendChild(nameEl);
      }
    }

    function derivedValueCreateToken(text, kind, onInsert, name) {
      const token = document.createElement('button');
      token.type = 'button';
      token.className = 'derived-token' + (kind ? ' is-' + kind : '');
      derivedValueAppendTokenContent(token, text, name);
      token.addEventListener('click', onInsert);
      return token;
    }

    function derivedValueBuildAssist(input) {
      const assist = document.createElement('div');
      assist.className = 'derived-assist';
      assist.hidden = true;

      const title = document.createElement('div');
      title.className = 'derived-assist-title';
      title.innerHTML = '<svg viewBox="0 0 24 24" aria-hidden="true"><path d="M12 3a6 6 0 0 0-3 11v3h6v-3a6 6 0 0 0-3-11Z"/><path d="M10 21h4"/></svg>';
      const titleText = document.createElement('span');
      titleText.textContent = tr('derived.assist.title', 'Assistance — cliquez un élément pour l’insérer');
      title.appendChild(titleText);
      assist.appendChild(title);

      const addGroup = (label, tokens) => {
        const group = document.createElement('div');
        group.className = 'derived-assist-group';
        const groupLabel = document.createElement('div');
        groupLabel.className = 'g-label';
        groupLabel.textContent = label;
        const wrap = document.createElement('div');
        wrap.className = 'derived-tokens';
        tokens.forEach((token) => wrap.appendChild(token));
        group.appendChild(groupLabel);
        group.appendChild(wrap);
        assist.appendChild(group);
      };

      const insert = (text) => derivedValueInsertText(input, text);

      const analogTokens = [];
      for (let index = 0; index <= derivedValueAnalogMax; ++index) {
        const ref = 'a' + String(index).padStart(2, '0');
        if (!dataReferenceUsable(ref)) continue;
        analogTokens.push(derivedValueCreateToken(ref, '', () => insert(ref), derivedEntityNames[ref]));
      }
      addGroup(tr('derived.assist.analog', 'Entrées analogiques'), analogTokens);

      const digitalTokens = dataValueCatalog
        .filter(value => value.kind === 5 && dataReferenceUsable(value.reference))
        .map(value => derivedValueCreateToken(value.reference, '', () => insert(value.reference), value.name));
      addGroup(tr('derived.assist.digital', 'Entrées digitales'), digitalTokens);

      const counterGroup = document.createElement('div');
      counterGroup.className = 'derived-assist-group';
      const counterLabel = document.createElement('div');
      counterLabel.className = 'g-label';
      counterLabel.textContent = tr('derived.assist.counters', 'Compteurs d’impulsions');
      const counterCol = document.createElement('div');
      counterCol.className = 'derived-counter-col';
      if (derivedCounterInputs.length === 0) {
        const empty = document.createElement('div');
        empty.className = 'derived-counter-hint';
        empty.textContent = tr('derived.assist.noCounter', 'Aucun compteur d’impulsions configuré.');
        counterCol.appendChild(empty);
      } else {
        const counterGrid = document.createElement('div');
        counterGrid.className = 'derived-counter-grid';
        derivedCounterInputs.forEach((index) => {
          const ref = 'i' + String(index).padStart(2, '0');
          const members = ['count', 'rate', 'total', 'flow'].map(member => ref + '.' + member).filter(dataReferenceUsable);
          if (!members.length) return;
          const token = document.createElement('button');
          token.type = 'button';
          token.className = 'derived-token';
          derivedValueAppendTokenContent(token, ref, derivedEntityNames[ref]);
          token.setAttribute('aria-haspopup', 'dialog');
          token.addEventListener('click', (event) => {
            event.preventDefault();
            event.stopPropagation();
            if (isAnchoredPopoverOpenFor(token)) {
              closeAnchoredPopover();
              return;
            }
            openCounterMemberPopover(token, members, (member) => insert(member));
          });
          counterGrid.appendChild(token);
        });
        counterCol.appendChild(counterGrid);
        const counterHint = document.createElement('div');
        counterHint.className = 'derived-counter-hint';
        counterHint.textContent = tr('derived.assist.counterHint', 'Cliquez un compteur pour choisir .count, .rate, .total ou .flow.');
        counterCol.appendChild(counterHint);
      }
      counterGroup.appendChild(counterLabel);
      counterGroup.appendChild(counterCol);
      assist.appendChild(counterGroup);

      const equipmentGroup = document.createElement('div');
      equipmentGroup.className = 'derived-assist-group';
      const equipmentLabel = document.createElement('div');
      equipmentLabel.className = 'g-label';
      equipmentLabel.textContent = tr('derived.assist.equipment', 'Données des équipements');
      const equipmentCol = document.createElement('div');
      equipmentCol.className = 'derived-counter-col';
      const equipmentByRef = new Map();
      dataValueCatalog.forEach((value) => {
        if (!Number.isInteger(value.equipment_slot) || !dataReferenceUsable(value.reference)) return;
        const slot = value.equipment_slot;
        if (!equipmentByRef.has(slot)) equipmentByRef.set(slot, []);
        equipmentByRef.get(slot).push(value.reference);
      });
      if (equipmentByRef.size === 0) {
        const empty = document.createElement('div');
        empty.className = 'derived-counter-hint';
        empty.textContent = tr('derived.assist.noEquipment', 'Aucun équipement disponible.');
        equipmentCol.appendChild(empty);
      } else {
        const equipmentGrid = document.createElement('div');
        equipmentGrid.className = 'derived-counter-grid';
        equipmentByRef.forEach((members, slot) => {
          const ref = 'pd' + slot;
          const token = document.createElement('button');
          token.type = 'button';
          token.className = 'derived-token';
          derivedValueAppendTokenContent(token, ref, poolLogicDeviceDisplayName(slot));
          token.setAttribute('aria-haspopup', 'dialog');
          token.addEventListener('click', (event) => {
            event.preventDefault();
            event.stopPropagation();
            if (isAnchoredPopoverOpenFor(token)) {
              closeAnchoredPopover();
              return;
            }
            openCounterMemberPopover(token, members, (member) => insert(member));
          });
          equipmentGrid.appendChild(token);
        });
        equipmentCol.appendChild(equipmentGrid);
        const equipmentHint = document.createElement('div');
        equipmentHint.className = 'derived-counter-hint';
        equipmentHint.textContent = tr('derived.assist.equipmentHint', 'Cliquez un équipement pour choisir une de ses mesures.');
        equipmentCol.appendChild(equipmentHint);
      }
      equipmentGroup.appendChild(equipmentLabel);
      equipmentGroup.appendChild(equipmentCol);
      assist.appendChild(equipmentGroup);

      const derivedTokens = [];
      for (let slot = 0; slot < derivedValueSlotCount; ++slot) {
        const ref = 'v' + String(slot).padStart(2, '0');
        if (!dataReferenceUsable(ref)) continue;
        derivedTokens.push(derivedValueCreateToken(ref, '', () => insert(ref), derivedEntityNames[ref]));
      }
      addGroup(tr('derived.assist.derived', 'Valeurs calculées'), derivedTokens);

      addGroup(tr('derived.assist.params', 'Coefficients'),
        derivedValueCoefficientKeys.map((key) => derivedValueCreateToken(key, '', () => insert(key))));
      addGroup(tr('derived.assist.operators', 'Opérateurs'),
        ['+', '-', '*', '/', '(', ')'].map((op) => derivedValueCreateToken(op, 'op', () => insert(op))));
      addGroup(tr('derived.assist.functions', 'Fonctions'),
        ['min', 'max', 'abs', 'clamp'].map((fn) => derivedValueCreateToken(fn, 'fn', () => insert(fn + '('))));

      const help = document.createElement('div');
      help.className = 'derived-assist-help';
      help.appendChild(document.createTextNode(tr('derived.assist.help1', 'Combinez plusieurs mesures avec + − × ÷ et des parenthèses. Une référence pointe vers une mesure live : ')));
      ['aNN', 'iNN.count', 'iNN.rate', 'iNN.total', 'iNN.flow', 'vNN'].forEach((code) => {
        const codeNode = document.createElement('code');
        codeNode.textContent = code;
        help.appendChild(codeNode);
        help.appendChild(document.createTextNode(' '));
      });
      help.appendChild(document.createTextNode(tr('derived.assist.help2', 'Fonctions : min, max, abs, clamp(x, min, max). Utilisez k0, k1, k2, k3 pour les réglages fins : la formule reste inchangée quand un coefficient change.')));

      const examples = document.createElement('div');
      examples.className = 'derived-examples';
      ['i01.flow - i02.flow', '100 * i02.total / i01.total', 'clamp(a01 - a02, 0, 50)', 'i01.total * k0 + k1'].forEach((expression) => {
        const chip = document.createElement('button');
        chip.type = 'button';
        chip.className = 'derived-example';
        chip.textContent = expression;
        chip.addEventListener('click', () => {
          input.value = expression;
          input.dispatchEvent(new Event('input', { bubbles: true }));
          input.focus();
        });
        examples.appendChild(chip);
      });
      help.appendChild(examples);
      assist.appendChild(help);
      return assist;
    }

    function derivedValueBuildCard(entry) {
      const card = document.createElement('article');
      card.className = 'derived-card';
      card.dataset.slot = String(entry.slot);

      const head = document.createElement('div');
      head.className = 'derived-card-head';

      const switchLabel = document.createElement('label');
      switchLabel.className = 'md3-switch md3-switch-compact';
      const switchInput = document.createElement('input');
      switchInput.type = 'checkbox';
      switchInput.checked = entry.enabled;
      switchInput.setAttribute('aria-label', tr('derived.toggle', 'Activer la valeur dérivée'));
      const switchTrack = document.createElement('span');
      switchTrack.className = 'md3-track';
      const switchThumb = document.createElement('span');
      switchThumb.className = 'md3-thumb';
      switchLabel.appendChild(switchInput);
      switchLabel.appendChild(switchTrack);
      switchLabel.appendChild(switchThumb);

      const idWrap = document.createElement('div');
      idWrap.className = 'derived-card-id' + (entry.enabled ? ' is-on' : '');
      const idValue = document.createElement('span');
      idValue.textContent = 'V' + String(entry.slot).padStart(2, '0');
      const idState = document.createElement('span');
      idState.className = 'state';
      idState.textContent = entry.enabled ? tr('derived.state.on', 'Activée') : tr('derived.state.off', 'Désactivée');
      idWrap.appendChild(idValue);
      idWrap.appendChild(idState);

      const nameWrap = document.createElement('div');
      nameWrap.className = 'derived-card-name';
      const nameInput = document.createElement('input');
      nameInput.type = 'text';
      nameInput.maxLength = 63;
      nameInput.value = entry.name;
      nameInput.placeholder = tr('derived.name.placeholder', 'Nom facultatif (capteur Home Assistant)');
      nameInput.setAttribute('aria-label', tr('derived.name.label', 'Nom de la valeur dérivée'));
      nameWrap.appendChild(nameInput);

      const unitWrap = document.createElement('div');
      unitWrap.className = 'derived-card-unit';
      const unitLabel = document.createElement('span');
      unitLabel.className = 'derived-mini-label';
      unitLabel.textContent = tr('derived.unit', 'Unité');
      const unitInput = document.createElement('input');
      unitInput.type = 'text';
      unitInput.maxLength = 7;
      unitInput.value = entry.unit;
      unitInput.placeholder = tr('derived.unit.placeholder', '°C, L…');
      unitInput.setAttribute('aria-label', tr('derived.unit', 'Unité'));
      unitWrap.appendChild(unitLabel);
      unitWrap.appendChild(unitInput);

      const precisionWrap = document.createElement('div');
      precisionWrap.className = 'derived-card-unit';
      const precisionLabel = document.createElement('span');
      precisionLabel.className = 'derived-mini-label';
      precisionLabel.textContent = tr('derived.precision', 'Précision');
      const precisionInput = document.createElement('input');
      precisionInput.type = 'number';
      precisionInput.min = '0';
      precisionInput.max = '6';
      precisionInput.step = '1';
      precisionInput.value = String(entry.precision);
      precisionInput.setAttribute('aria-label', tr('derived.precision', 'Précision'));
      precisionWrap.appendChild(precisionLabel);
      precisionWrap.appendChild(precisionInput);

      const aggWrap = document.createElement('div');
      aggWrap.className = 'derived-card-agg';
      const aggLabel = document.createElement('span');
      aggLabel.className = 'derived-mini-label';
      aggLabel.textContent = tr('derived.aggregation', 'Agrégation');
      const aggSelect = document.createElement('select');
      aggSelect.setAttribute('aria-label', tr('derived.aggregation', 'Agrégation'));
      derivedValueAggregationOptions().forEach((option) => {
        const opt = document.createElement('option');
        opt.value = String(option.value);
        opt.textContent = option.label;
        aggSelect.appendChild(opt);
      });
      aggSelect.value = String(entry.aggregation);
      aggWrap.appendChild(aggLabel);
      aggWrap.appendChild(aggSelect);

      head.appendChild(switchLabel);
      head.appendChild(idWrap);
      head.appendChild(nameWrap);
      head.appendChild(unitWrap);
      head.appendChild(precisionWrap);
      head.appendChild(aggWrap);

      const body = document.createElement('div');
      body.className = 'derived-card-body';

      const fieldLabel = document.createElement('div');
      fieldLabel.className = 'derived-field-label';
      const fieldTitle = document.createElement('span');
      fieldTitle.textContent = tr('derived.formula', 'Formule');
      const fieldHint = document.createElement('span');
      fieldHint.className = 'hint';
      fieldHint.textContent = tr('derived.formula.hint', 'Résultat = expression évaluée à chaque mise à jour');
      fieldLabel.appendChild(fieldTitle);
      fieldLabel.appendChild(fieldHint);

      const formulaRow = document.createElement('div');
      formulaRow.className = 'derived-formula-row';
      const formulaBox = document.createElement('div');
      formulaBox.className = 'derived-formula';
      const formulaInput = document.createElement('input');
      formulaInput.type = 'text';
      formulaInput.maxLength = 191;
      formulaInput.value = entry.expr;
      formulaInput.spellcheck = false;
      formulaInput.autocomplete = 'off';
      formulaInput.setAttribute('aria-label', tr('derived.formula', 'Formule'));
      formulaBox.appendChild(formulaInput);
      const insertBtn = document.createElement('button');
      insertBtn.type = 'button';
      insertBtn.className = 'derived-insert-btn';
      insertBtn.innerHTML = '<svg viewBox="0 0 24 24" aria-hidden="true"><path d="M12 5v14M5 12h14"/></svg>';
      const insertLabel = document.createElement('span');
      insertLabel.textContent = tr('derived.insert', 'Insérer');
      insertBtn.appendChild(insertLabel);
      formulaRow.appendChild(formulaBox);
      formulaRow.appendChild(insertBtn);

      const assist = derivedValueBuildAssist(formulaInput);
      assist.hidden = entry.slot !== 0;

      const krow = document.createElement('div');
      krow.className = 'derived-krow';
      const coefficientInputs = [];
      derivedValueCoefficientKeys.forEach((key) => {
        const field = document.createElement('div');
        field.className = 'derived-kfield';
        const label = document.createElement('label');
        label.textContent = tr('derived.coefficient', 'Coefficient') + ' ' + key;
        const box = document.createElement('div');
        box.className = 'derived-kbox';
        const badge = document.createElement('span');
        badge.className = 'kk';
        badge.textContent = key;
        const input = document.createElement('input');
        input.type = 'text';
        input.inputMode = 'decimal';
        input.value = String(entry[key]);
        input.setAttribute('aria-label', label.textContent);
        box.appendChild(badge);
        box.appendChild(input);
        field.appendChild(label);
        field.appendChild(box);
        krow.appendChild(field);
        coefficientInputs.push({ key: key, input: input });
      });

      const effectWrap = document.createElement('div');
      effectWrap.className = 'derived-effect';
      const effectBadge = document.createElement('span');
      effectBadge.className = 'derived-effect-badge';
      effectWrap.appendChild(effectBadge);
      krow.appendChild(effectWrap);

      body.appendChild(fieldLabel);
      body.appendChild(formulaRow);
      body.appendChild(assist);
      body.appendChild(krow);
      card.appendChild(head);
      card.appendChild(body);

      const syncIdState = () => {
        idWrap.classList.toggle('is-on', entry.enabled === true);
        idState.textContent = entry.enabled ? tr('derived.state.on', 'Activée') : tr('derived.state.off', 'Désactivée');
        head.classList.toggle('is-off', entry.enabled !== true);
        // A disabled value keeps only its header line; every field below is hidden.
        body.hidden = entry.enabled !== true;
      };
      const clearFormulaError = () => {
        formulaBox.classList.remove('is-error');
        fieldHint.classList.remove('is-error');
        fieldHint.textContent = tr('derived.formula.hint', 'Résultat = expression évaluée à chaque mise à jour');
      };

      switchInput.addEventListener('change', () => {
        entry.enabled = switchInput.checked;
        syncIdState();
        derivedValuesRefreshDirtyState();
      });
      nameInput.addEventListener('input', () => {
        entry.name = nameInput.value;
        derivedValuesRefreshDirtyState();
      });
      unitInput.addEventListener('input', () => {
        entry.unit = unitInput.value;
        derivedValuesRefreshDirtyState();
      });
      precisionInput.addEventListener('input', () => {
        entry.precision = precisionInput.valueAsNumber;
        derivedValuesRefreshDirtyState();
      });
      aggSelect.addEventListener('change', () => {
        entry.aggregation = Number(aggSelect.value) || 0;
        derivedValuesRefreshDirtyState();
      });
      formulaInput.addEventListener('input', () => {
        entry.expr = formulaInput.value;
        clearFormulaError();
        if (!entry.expr.trim()) {
          formulaBox.classList.add('is-error');
          fieldHint.classList.add('is-error');
          fieldHint.textContent = tr('derived.formula.empty', 'Expression requise');
        }
        derivedValuesRefreshDirtyState();
      });
      insertBtn.addEventListener('click', () => {
        assist.hidden = !assist.hidden;
        if (!assist.hidden) formulaInput.focus();
      });
      coefficientInputs.forEach((item) => {
        item.input.addEventListener('input', () => {
          entry[item.key] = item.input.value;
          try {
            derivedValueNormalizeNumber(item.input.value);
            setConfigFieldValidationState(item.input, true, '');
          } catch (error) {
            setConfigFieldValidationState(item.input, false, error.message);
          }
          derivedValuesRefreshDirtyState();
        });
      });

      entry.elements = {
        card: card,
        head: head,
        idWrap: idWrap,
        nameInput: nameInput,
        aggSelect: aggSelect,
        formulaInput: formulaInput,
        formulaBox: formulaBox,
        assist: assist,
        effectBadge: effectBadge
      };
      syncIdState();
      return card;
    }

    function derivedValuesRefreshDirtyState() {
      if (!derivedValuesState) return;
      let dirty = false;
      derivedValuesState.entries.forEach((entry) => {
        if (!entry || !entry.elements) return;
        const keys = derivedValueChangedKeys(entry);
        if (keys.length > 0) dirty = true;
        const badge = entry.elements.effectBadge;
        if (!badge) return;
        badge.classList.remove('is-restart', 'is-live');
        if (keys.some((key) => !derivedValueCoefficientKeys.includes(key))) {
          badge.textContent = tr('derived.effect.restart', 'Redémarrage requis');
          badge.classList.add('is-restart');
        } else if (keys.length > 0) {
          badge.textContent = tr('derived.effect.live', 'Coefficients : effet immédiat');
          badge.classList.add('is-live');
        } else {
          badge.textContent = tr('derived.effect.saved', 'À jour');
        }
      });
      if (dirty) derivedValuesSetStatus(tr('derived.dirty', 'Modifications non enregistrées.'), 'busy');
    }

    function derivedIntroNode(tag, className, text) {
      const node = document.createElement(tag);
      if (className) node.className = className;
      if (typeof text === 'string' && text.length) node.textContent = text;
      return node;
    }

    function renderDerivedIntro() {
      const host = document.getElementById('derivedIntro');
      if (!host) return;
      host.textContent = '';

      // Always-visible description of the page and what a calculated value is.
      host.appendChild(derivedIntroNode('p', 'derived-intro-lead',
        tr('derived.intro.desc', 'Cette page définit jusqu’à 5 valeurs calculées à partir de vos mesures. Une valeur calculée est une mesure produite par une formule combinant vos autres mesures (entrées analogiques, compteurs d’impulsions, autres valeurs calculées) ; elle se comporte comme une mesure à part entière : nom, unité, précision, historique et publication MQTT / Home Assistant.')));

      // Foldable details.
      const toggle = derivedIntroNode('button', 'derived-intro-toggle');
      toggle.type = 'button';
      toggle.setAttribute('aria-expanded', derivedIntroExpanded ? 'true' : 'false');
      const chevron = derivedIntroNode('span', 'derived-intro-chevron' + (derivedIntroExpanded ? ' is-open' : ''));
      chevron.innerHTML = '<svg viewBox="0 0 24 24" aria-hidden="true"><path d="M6 9l6 6 6-6"/></svg>';
      const toggleLabel = derivedIntroNode('span', 'derived-intro-toggle-label',
        tr(derivedIntroExpanded ? 'derived.intro.less' : 'derived.intro.more',
           derivedIntroExpanded ? 'Moins d’infos' : 'Plus d’infos'));
      toggle.appendChild(chevron);
      toggle.appendChild(toggleLabel);
      host.appendChild(toggle);

      const details = derivedIntroNode('div', 'derived-intro-details');
      details.hidden = !derivedIntroExpanded;
      details.appendChild(derivedIntroNode('p', 'derived-intro-sub', tr('derived.intro.effects', 'Effet des réglages')));
      const effects = derivedIntroNode('ul', 'derived-intro-list');
      [
        tr('derived.intro.effectRestart', 'Activation, nom, unité, précision, agrégation et formule : au redémarrage.'),
        tr('derived.intro.effectLive', 'Coefficients k0, k1, k2, k3 : immédiat.'),
        tr('derived.intro.effectDiscovery', 'Annonce MQTT Discovery : au redémarrage, uniquement pour les valeurs activées.')
      ].forEach((text) => effects.appendChild(derivedIntroNode('li', null, text)));
      details.appendChild(effects);

      const agg = derivedIntroNode('p', 'derived-intro-sub');
      agg.appendChild(derivedIntroNode('strong', null, tr('derived.intro.aggregation', 'Agrégation')));
      agg.appendChild(derivedIntroNode('span', 'soft', ' ' + tr('derived.intro.aggregationText', '— comment la valeur est enregistrée dans l’historique.')));
      details.appendChild(agg);
      const aggList = derivedIntroNode('ul', 'derived-intro-list');
      [
        tr('derived.intro.aggGaugeRate', 'Jauge / Taux : moyenne pondérée dans le temps (température, pH, débit).'),
        tr('derived.intro.aggCounter', 'Compteur : somme des variations, remises à zéro ignorées (volume, énergie).')
      ].forEach((text) => aggList.appendChild(derivedIntroNode('li', null, text)));
      details.appendChild(aggList);
      host.appendChild(details);

      toggle.addEventListener('click', () => {
        derivedIntroExpanded = !derivedIntroExpanded;
        details.hidden = !derivedIntroExpanded;
        toggle.setAttribute('aria-expanded', derivedIntroExpanded ? 'true' : 'false');
        chevron.classList.toggle('is-open', derivedIntroExpanded);
        toggleLabel.textContent = tr(derivedIntroExpanded ? 'derived.intro.less' : 'derived.intro.more',
                                     derivedIntroExpanded ? 'Moins d’infos' : 'Plus d’infos');
      });
    }

    function renderDerivedValues() {
      renderDerivedIntro();
      const list = document.getElementById('derivedValuesList');
      if (!list) return;
      list.textContent = '';
      if (!derivedValuesState || !Array.isArray(derivedValuesState.entries)) return;
      derivedValuesState.entries.forEach((entry) => {
        if (entry) list.appendChild(derivedValueBuildCard(entry));
      });
      derivedValuesRefreshDirtyState();
    }

    function renderDerivedValuesIfLoaded() {
      if (derivedValuesState) renderDerivedValues();
    }

    // Pulse-counter inputs are the only digital inputs usable in a formula; a
    // state-mode input has no .count/.rate/.total/.flow reference.
    async function loadDerivedCounterInputs() {
      const found = [];
      const pending = [];
      for (let index = 0; index <= derivedValueDigitalMax; ++index) {
        const ref = 'i' + String(index).padStart(2, '0');
        const moduleName = 'io/input/' + ref;
        pending.push((async () => {
          try {
            const response = await fetchJsonResponse(
              '/api/flowcfg/module?name=' + encodeURIComponent(moduleName),
              { cache: 'no-store' }
            );
            if (response.res.ok && response.data && response.data.ok === true && response.data.data) {
              const data = response.data.data;
              if (Number(data.mode) === 1) { // IO_DIGITAL_INPUT_COUNTER
                found.push(index);
                const rawName = data[ref + '_name'];
                const name = typeof rawName === 'string' ? rawName.trim() : '';
                if (name) derivedEntityNames[ref] = name;
              }
            }
          } catch (err) {
          }
        })());
      }
      await Promise.all(pending);
      found.sort((a, b) => a - b);
      derivedCounterInputs = found;
    }

    // Display names used by the assistance tooltips. Calculated values and pulse
    // counters come from their config modules; analog inputs come from the IO
    // topology, where bound slots expose `config_name`.
    async function loadDerivedEntityNames() {
      if (derivedValuesState && Array.isArray(derivedValuesState.entries)) {
        derivedValuesState.entries.forEach((entry) => {
          if (!entry) return;
          const name = String(entry.name || '').trim();
          if (name) derivedEntityNames['v' + String(entry.slot).padStart(2, '0')] = name;
        });
      }
      try {
        const topology = await fetchIoTopology(false);
        const slots = Array.isArray(topology && topology.io_slots) ? topology.io_slots : [];
        slots.forEach((row) => {
          if (!row || String(row.io_slot || '') !== 'analog_in') return;
          const index = Number(row.io_slot_index);
          const name = String(row.config_name || '').trim();
          if (Number.isFinite(index) && name) {
            derivedEntityNames['a' + String(index).padStart(2, '0')] = name;
          }
        });
      } catch (err) {
      }
    }

    async function loadDerivedValues(force) {
      if (derivedValuesState && !force) return;
      const reloadBtn = document.getElementById('derivedValuesReload');
      const applyBtn = document.getElementById('derivedValuesApply');
      if (reloadBtn) reloadBtn.disabled = true;
      if (applyBtn) applyBtn.disabled = true;
      derivedValuesSetStatus(tr('derived.loading', 'Chargement des valeurs calculées…'), 'busy');

      try {
        const entries = await Promise.all(Array.from({ length: derivedValueSlotCount }, async (_, slot) => {
          const response = await fetchJsonResponse(
            '/api/flowcfg/module?name=' + encodeURIComponent(derivedValueModuleName(slot)),
            { cache: 'no-store' }
          );
          if (!response.res.ok || !response.data || response.data.ok !== true || !response.data.data)
            throw new Error(tr('derived.loadFailed', 'Lecture de configuration échouée.'));
          return derivedValueEntryFromData(slot, response.data.data);
        }));
        await loadDataValueCatalog();
        await loadDerivedCounterInputs();
        await loadPoolLogicDeviceSlotLabels(false);
        entries.forEach((entry) => { entry.original = derivedValueSnapshot(entry); });
        derivedValuesState = { entries };
        await loadDerivedEntityNames();
        renderDerivedValues();
        derivedValuesSetStatus(tr('derived.loaded', 'Configuration chargée.'), 'ok');
      } catch (error) {
        derivedValuesSetStatus(error.message, 'error');
      } finally {
        if (reloadBtn) reloadBtn.disabled = false;
        if (applyBtn) applyBtn.disabled = !derivedValuesState;
      }
    }

    function onDerivedValuesPageShown() {
      renderDerivedIntro();
      if (!derivedValuesState) loadDerivedValues(false).catch(() => {});
    }

    function derivedValueBuildPatch(entries) {
      const patch = {};
      entries.forEach((entry) => {
        if (!entry) return;
        const current = derivedValueSnapshot(entry);
        const coefficients = {};
        derivedValueCoefficientKeys.forEach((key) => {
          coefficients[key] = derivedValueNormalizeNumber(current[key]);
        });
        if (!current.expr.trim() || !Number.isInteger(current.precision) || current.precision < 0 || current.precision > 6)
          throw new Error(tr('derived.invalidDefinition', 'Formule et précision valides requises.'));
        const delta = {};
        derivedValueSnapshotKeys.forEach((key) => {
          if (current[key] !== entry.original[key]) delta[key] = derivedValueCoefficientKeys.includes(key) ? coefficients[key] : current[key];
        });
        if (Object.keys(delta).length > 0) patch[derivedValueModuleName(entry.slot)] = delta;
      });

      return patch;
    }

    async function applyDerivedValues() {
      if (!derivedValuesState) return;
      const reloadBtn = document.getElementById('derivedValuesReload');
      const applyBtn = document.getElementById('derivedValuesApply');

      let patch;
      try {
        patch = derivedValueBuildPatch(derivedValuesState.entries);
      } catch (error) {
        derivedValuesSetStatus(error.message, 'error');
        return;
      }

      if (Object.keys(patch).length === 0) {
        derivedValuesSetStatus(tr('derived.noChange', 'Aucune modification à appliquer.'), 'ok');
        return;
      }

      if (reloadBtn) reloadBtn.disabled = true;
      if (applyBtn) applyBtn.disabled = true;
      derivedValuesSetStatus(tr('derived.applying', 'Application en cours…'), 'busy');
      try {
        const response = await fetchJsonResponse(
          '/api/flowcfg/apply',
          createFormPostOptions({ patch: JSON.stringify(patch) })
        );
        if (!response.res.ok || !response.data || response.data.ok !== true) {
          throw new Error(extractApiErrorMessage(response.data, tr('derived.applyFailed', 'Application échouée.')));
        }
        derivedValuesState.entries.forEach((entry) => { if (entry) entry.original = derivedValueSnapshot(entry); });
        derivedValuesRefreshDirtyState();
        derivedValuesSetStatus(tr('derived.applied', 'Enregistré. Activation, nom, agrégation et formule prennent effet au redémarrage ; les coefficients k0, k1, k2, k3 sont appliqués immédiatement. L’annonce MQTT Discovery sera publiée au redémarrage pour les valeurs activées.'), 'ok');
      } catch (err) {
        derivedValuesSetStatus(tr('derived.applyFailed', 'Application échouée : {err}').replace('{err}', String(err)), 'error');
      } finally {
        if (reloadBtn) reloadBtn.disabled = false;
        if (applyBtn) applyBtn.disabled = false;
      }
    }

    async function loadTftSensorDataValueInfo(moduleName) {
      const doc = configDocFor(moduleName, 'runtime_ui_id', []);
      if (isTftSensorRuntimeUiDoc(doc)) await loadDataValueCatalog();
    }

    let modbusDeviceOptions = null;
    let modbusDeviceOptionsLoadedAt = 0;
    async function ensureModbusDeviceOptions() {
      // Fetch only on opening a Modbus Config Store branch; never while
      // loading the dashboard. Cache briefly to limit ESP32 HTTP pressure.
      if (Array.isArray(modbusDeviceOptions) &&
          Date.now() - modbusDeviceOptionsLoadedAt < 60000) return;
      try {
        const res = await fetchWithBusyRetry('/api/modbus/ports', { cache: 'no-store' });
        const data = await res.json();
        if (!res.ok || !data || data.ok !== true || !Array.isArray(data.devices)) return;
        modbusDeviceOptions = data.devices
          .filter(item => Number.isInteger(Number(item.id)) && Number(item.id) >= 0 && Number(item.id) < 16)
          .map(item => ({
            value: Number(item.id),
            label: String(item.label || ('Equipement ' + (Number(item.id) + 1))).trim()
              + ' (' + String(item.baud || '-') + ' bauds)'
          }));
        modbusDeviceOptionsLoadedAt = Date.now();
      } catch (err) {
        // Keep the standard numeric field as fallback when diagnostic
        // endpoint is temporarily unavailable.
      }
    }

    function dynamicNextionMotionInputOptions(enumOptions) {
      // ConfigStore's motion_io_id is a stable IoId (i00=64, i07=71).
      // Show the actual configured digital input name, not a raw module path.
      return enumOptions.map((entry) => {
        if (!entry || typeof entry !== 'object') return entry;
        const ioId = Number(entry.value);
        if (!Number.isInteger(ioId) || ioId < 64 || ioId >= 80) return entry;
        const ref = 'i' + String(ioId - 64).padStart(2, '0');
        const name = String(nextionMotionInputNames.get(ioId) ||
          cfgTreeNodeTextNames['io/input/' + ref] || '').trim();
        if (!name || name.toLowerCase() === ref) return entry;
        // Keeping iXX in the visible label avoids ambiguity if two inputs
        // have the same friendly name. option.value remains unchanged.
        return Object.assign({}, entry, { label: name + ' (' + ref + ')' });
      });
    }

    async function loadNextionMotionInputNames() {
      nextionMotionInputNames.clear();
      try {
        // One already-supported topology request instead of 16 ConfigStore
        // module reads. The topology exposes the same configured IO names.
        const topology = await fetchIoTopology(true);
        const slots = Array.isArray(topology && topology.io_slots) ? topology.io_slots : [];
        slots.forEach((slot) => {
          const ioId = Number(slot && slot.io_id);
          const index = Number(slot && slot.io_slot_index);
          if (!Number.isInteger(ioId) || !Number.isInteger(index) ||
              index < 0 || index >= 16 || ioId !== 64 + index ||
              String(slot.kind || '').toLowerCase() !== 'digital_in') return;
          const name = String(slot.config_name || '').trim();
          if (name) nextionMotionInputNames.set(ioId, name);
        });
      } catch (error) {
        // A temporary topology outage must not prevent editing Nextion
        // settings: retain the existing safe numeric enum labels.
      }
    }

    function configEnumOptionsForField(moduleName, key, doc) {
      if (/^network\/modbus-tcp\/(?:502|503|504)$/.test(String(moduleName || '').toLowerCase()) &&
          key === 'device_id' && Array.isArray(modbusDeviceOptions) &&
          modbusDeviceOptions.length > 0) return modbusDeviceOptions;
      const options = (doc && Array.isArray(doc._enumOptions)) ? doc._enumOptions : null;
      if (!options) return null;
      if (['hmi/nextion', 'tft/s3'].includes(String(moduleName || '').toLowerCase()) && key === 'motion_io_id' &&
          String(doc.enum_set || '') === 'flowio_logical_input_digital') {
        return dynamicNextionMotionInputOptions(options);
      }
      if (isWaveshareProfile() && isPoolLogicDeviceSlotField(moduleName, key, doc)) {
        return dynamicPoolLogicDeviceSlotOptions(options);
      }
      if (isTftSensorRuntimeUiDoc(doc)) {
        return dynamicTftRuntimeUiOptions(options);
      }
      return options;
    }

    async function loadPoolLogicDeviceSlotLabels(forceReload) {
      await ensureFlowCfgPoolDeviceOptions(forceReload);
    }

    function closeAnchoredPopover() {
      if (!activeAnchoredPopover) return;
      const state = activeAnchoredPopover;
      activeAnchoredPopover = null;
      if (state.outsideHandler) {
        document.removeEventListener('mousedown', state.outsideHandler, true);
      }
      if (state.keyHandler) {
        document.removeEventListener('keydown', state.keyHandler, true);
      }
      if (state.repositionHandler) {
        window.removeEventListener('resize', state.repositionHandler, true);
        window.removeEventListener('scroll', state.repositionHandler, true);
      }
      if (state.popover && state.popover.parentNode) {
        state.popover.parentNode.removeChild(state.popover);
      }
      if (typeof state.onClose === 'function') {
        state.onClose(state.trigger);
      }
    }

    function positionAnchoredPopover(popover, anchorEl, options) {
      if (!popover || !anchorEl) return;
      const opts = options || {};
      const alignLeft = opts.align === 'left';
      const offset = Number.isFinite(opts.offset) ? opts.offset : 10;
      const anchorRect = anchorEl.getBoundingClientRect();
      const popRect = popover.getBoundingClientRect();
      const margin = 12;
      let left = alignLeft ? anchorRect.left : anchorRect.left + (anchorRect.width / 2) - (popRect.width / 2);
      let top = anchorRect.bottom + offset;
      left = Math.max(margin, Math.min(left, window.innerWidth - popRect.width - margin));
      if (top + popRect.height > window.innerHeight - margin) {
        top = Math.max(margin, anchorRect.top - popRect.height - offset);
      }
      popover.style.left = Math.round(left) + 'px';
      popover.style.top = Math.round(top) + 'px';
    }

    function openAnchoredPopover(trigger, popover, options) {
      if (!trigger || !popover) return;
      const opts = options || {};
      closeAnchoredPopover();
      document.body.appendChild(popover);
      if (typeof opts.onOpen === 'function') opts.onOpen(trigger);
      positionAnchoredPopover(popover, trigger, opts);

      const outsideHandler = (event) => {
        const target = event && event.target;
        if (popover.contains(target) || trigger.contains(target)) return;
        closeAnchoredPopover();
      };
      const keyHandler = (event) => {
        if (event && event.key === 'Escape') {
          closeAnchoredPopover();
        }
      };
      const repositionHandler = () => {
        if (!activeAnchoredPopover || activeAnchoredPopover.popover !== popover) return;
        positionAnchoredPopover(popover, trigger, opts);
      };

      document.addEventListener('mousedown', outsideHandler, true);
      document.addEventListener('keydown', keyHandler, true);
      window.addEventListener('resize', repositionHandler, true);
      window.addEventListener('scroll', repositionHandler, true);
      activeAnchoredPopover = { popover, trigger, outsideHandler, keyHandler, repositionHandler, onClose: opts.onClose };
    }

    function isAnchoredPopoverOpenFor(trigger) {
      return !!activeAnchoredPopover && activeAnchoredPopover.trigger === trigger;
    }

    function enumOptionColor(enumOptions, value) {
      if (!Array.isArray(enumOptions)) return '';
      const currentValue = String(value ?? '');
      for (const opt of enumOptions) {
        if (!opt || typeof opt !== 'object') continue;
        if (String(opt.value) !== currentValue) continue;
        return (typeof opt.color === 'string') ? opt.color.trim() : '';
      }
      return '';
    }

    function updateColorTriggerVisual(trigger, enumOptions, value) {
      if (!trigger) return;
      const color = enumOptionColor(enumOptions, value) || '#FFFFFF';
      trigger.style.background = color;
      trigger.dataset.color = color;
      trigger.setAttribute('aria-label', 'Couleur ' + color);
      trigger.title = color;
    }

    function openColorPickerPopover(trigger, inputEl, enumOptions) {
      if (!trigger || !inputEl || !Array.isArray(enumOptions) || !enumOptions.length) return;
      const currentValue = String(inputEl.value ?? '');
      const popover = document.createElement('div');
      popover.className = 'color-picker-popover';
      popover.setAttribute('role', 'dialog');
      popover.setAttribute('aria-modal', 'false');

      const grid = document.createElement('div');
      grid.className = 'color-picker-grid';
      enumOptions.forEach((opt) => {
        if (!opt || typeof opt !== 'object') return;
        const color = (typeof opt.color === 'string') ? opt.color.trim() : '';
        if (!color) return;
        const swatch = document.createElement('button');
        swatch.type = 'button';
        swatch.className = 'color-picker-swatch';
        swatch.style.background = color;
        swatch.dataset.color = color;
        swatch.setAttribute('aria-label', color);
        swatch.title = color;
        if (String(opt.value) === currentValue) {
          swatch.classList.add('is-selected');
        }
        swatch.addEventListener('click', () => {
          inputEl.value = String(opt.value);
          updateColorTriggerVisual(trigger, enumOptions, inputEl.value);
          inputEl.dispatchEvent(new Event('input', { bubbles: true }));
          inputEl.dispatchEvent(new Event('change', { bubbles: true }));
          closeAnchoredPopover();
        });
        grid.appendChild(swatch);
      });
      popover.appendChild(grid);
      openAnchoredPopover(trigger, popover);
    }

    function openCounterMemberPopover(trigger, members, onPick) {
      if (!trigger || !Array.isArray(members) || !members.length || typeof onPick !== 'function') return;
      const popover = document.createElement('div');
      popover.className = 'color-picker-popover counter-member-popover';
      popover.setAttribute('role', 'dialog');
      popover.setAttribute('aria-modal', 'false');
      const list = document.createElement('div');
      list.className = 'counter-member-list';
      members.forEach((member) => {
        const option = document.createElement('button');
        option.type = 'button';
        option.className = 'counter-member-option';
        option.textContent = member;
        option.addEventListener('click', () => {
          onPick(member);
          closeAnchoredPopover();
        });
        list.appendChild(option);
      });
      popover.appendChild(list);
      openAnchoredPopover(trigger, popover);
    }

    function createColorPickerControl(doc, key, value, enumOptions) {
      const input = document.createElement('input');
      input.type = 'hidden';
      input.className = 'control-color-input';
      input.dataset.key = key;
      input.dataset.kind = configNumericKind(doc, value);
      input.dataset.label = (doc && typeof doc.label === 'string' && doc.label.length > 0) ? doc.label : key;
      input.value = String(value ?? '');
      storeConfigFieldInitialValue(input, value);

      const trigger = document.createElement('button');
      trigger.type = 'button';
      trigger.className = 'control-color-trigger';
      trigger.setAttribute('aria-haspopup', 'dialog');
      updateColorTriggerVisual(trigger, enumOptions, input.value);
      trigger.addEventListener('click', (event) => {
        event.preventDefault();
        event.stopPropagation();
        if (isAnchoredPopoverOpenFor(trigger)) {
          closeAnchoredPopover();
          return;
        }
        openColorPickerPopover(trigger, input, enumOptions);
      });

      return { input, trigger };
    }

    function dependencyMaskSlotFromModule(moduleName) {
      const clean = nettoyerNomFlowCfg(moduleName).toLowerCase();
      const match = clean.match(/^pdm\/pd(\d{1,2})$/);
      if (!match) return -1;
      const slot = Number.parseInt(match[1], 10);
      return (Number.isFinite(slot) && slot >= 0 && slot < 24) ? slot : -1;
    }

    function dependencyMaskOutputRef(option) {
      const outputs = (option && Array.isArray(option.outputs)) ? option.outputs : [];
      if (outputs.length === 0) return '';
      const output = Number.parseInt(outputs[0], 10);
      return Number.isFinite(output) ? poolLogicDeviceSlotRef(output) : '';
    }

    function dependencyMaskOptionLabel(option) {
      const slot = Number.parseInt(option && option.value, 10);
      const ref = dependencyMaskOutputRef(option);
      const fallbackRef = ref || (Number.isFinite(slot) ? ('pd' + String(slot)) : '');
      const name = (option && typeof option.name === 'string' && option.name.trim().length > 0)
        ? option.name.trim()
        : '';
      return name ? (fallbackRef + ' \u2014 ' + name) : fallbackRef;
    }

    function dependencyMaskTriggerSummary(entries, mask) {
      const selected = entries
        .filter((option) => (mask & (1 << Number.parseInt(option.value, 10))) !== 0)
        .map((option) => dependencyMaskOutputRef(option) || ('pd' + String(option.value)));
      if (selected.length === 0) {
        return { text: tr('config.dependsMask.none', 'Aucune'), full: '' };
      }
      if (selected.length <= 3) {
        const text = selected.join(', ');
        return { text, full: text };
      }
      const text = selected.length + ' ' + tr('config.dependsMask.suffix', 'dépendances');
      return { text, full: selected.join(', ') };
    }

    function updateDependencyMaskTrigger(trigger, entries, mask) {
      if (!trigger) return;
      const summary = dependencyMaskTriggerSummary(entries, mask);
      trigger.textContent = summary.text;
      trigger.title = summary.full || summary.text;
      trigger.setAttribute('aria-label', tr('config.dependsMask.aria', 'Dépendances : ') + summary.text);
    }

    function openDependencyMaskPopover(trigger, popover) {
      if (!trigger || !popover) return;
      openAnchoredPopover(trigger, popover, {
        align: 'left',
        offset: 8,
        onOpen: (node) => node.setAttribute('aria-expanded', 'true'),
        onClose: (node) => node.setAttribute('aria-expanded', 'false')
      });
    }

    function buildDependencyMaskEditor(doc, key, value, moduleName) {
      const allOptions = Array.isArray(flowCfgPoolDeviceOptions) ? flowCfgPoolDeviceOptions : [];
      const currentSlot = dependencyMaskSlotFromModule(moduleName);
      const entries = allOptions.filter((option) => Number.parseInt(option && option.value, 10) !== currentSlot);

      let mask = 0;
      const parsedMask = Number.parseInt(value, 10);
      if (Number.isFinite(parsedMask)) mask = Math.max(0, Math.trunc(parsedMask)) & 0xFFFFFF;

      const input = document.createElement('input');
      input.type = 'hidden';
      input.className = 'control-input dependency-mask-input';
      input.dataset.key = key;
      input.dataset.kind = 'int';
      input.dataset.label = (doc && typeof doc.label === 'string' && doc.label.length > 0) ? doc.label : key;
      input.value = String(mask);
      storeConfigFieldInitialValue(input, mask);

      const trigger = document.createElement('button');
      trigger.type = 'button';
      trigger.className = 'control-input dependency-mask-trigger';
      trigger.setAttribute('aria-haspopup', 'dialog');
      trigger.setAttribute('aria-expanded', 'false');

      const popover = document.createElement('div');
      popover.className = 'dependency-mask-popover';
      popover.setAttribute('role', 'dialog');

      entries.forEach((option) => {
        const slot = Number.parseInt(option.value, 10);
        if (!Number.isFinite(slot)) return;
        const optionRow = document.createElement('label');
        optionRow.className = 'dependency-mask-option';
        const box = document.createElement('input');
        box.type = 'checkbox';
        box.value = String(slot);
        box.checked = (mask & (1 << slot)) !== 0;
        box.addEventListener('change', () => {
          if (box.checked) mask |= (1 << slot);
          else mask &= ~(1 << slot);
          mask &= 0xFFFFFF;
          input.value = String(mask);
          updateDependencyMaskTrigger(trigger, entries, mask);
          input.dispatchEvent(new Event('input', { bubbles: true }));
          input.dispatchEvent(new Event('change', { bubbles: true }));
        });
        const optionText = document.createElement('span');
        optionText.textContent = dependencyMaskOptionLabel(option);
        optionRow.appendChild(box);
        optionRow.appendChild(optionText);
        popover.appendChild(optionRow);
      });

      if (entries.length === 0) {
        const empty = document.createElement('div');
        empty.className = 'dependency-mask-empty';
        empty.textContent = tr('config.dependsMask.empty', 'Aucun autre appareil disponible.');
        popover.appendChild(empty);
      }

      updateDependencyMaskTrigger(trigger, entries, mask);
      if (!allOptions.length) {
        trigger.disabled = true;
        trigger.textContent = tr('output.optionsMissing', 'Options équipement indisponibles. Actualisez pour réessayer.');
      }
      trigger.addEventListener('click', (event) => {
        event.preventDefault();
        event.stopPropagation();
        if (isAnchoredPopoverOpenFor(trigger)) {
          closeAnchoredPopover();
          return;
        }
        openDependencyMaskPopover(trigger, popover);
      });

      const root = document.createElement('div');
      root.className = 'dependency-mask-control';
      root.appendChild(trigger);
      root.appendChild(input);
      return { element: root, input };
    }

    function formatConfigValueForDisplay(value, displayFormat, doc) {
      if (displayFormat === 'hex' && typeof value === 'number' && Number.isFinite(value)) {
        const raw = Math.max(0, Math.trunc(value));
        const width = raw <= 0xFF ? 2 : 0;
        const hex = raw.toString(16).toUpperCase();
        return '0x' + (width > 0 ? hex.padStart(width, '0') : hex);
      }
      const configuredDecimalPlaces = configNumericConstraint(doc, 'decimal_places');
      if (configuredDecimalPlaces !== null && typeof value === 'number' && Number.isFinite(value)) {
        const decimalPlaces = Math.max(0, Math.min(10, Math.trunc(configuredDecimalPlaces)));
        return value.toFixed(decimalPlaces);
      }
      return String(value ?? '');
    }

    function parseConfigNumericValueDetailed(rawValue, kind, displayFormat) {
      if (displayFormat === 'hex') {
        if (typeof rawValue === 'number' && Number.isFinite(rawValue)) {
          return { ok: true, value: Math.max(0, Math.trunc(rawValue)) };
        }
        const raw = String(rawValue ?? '').trim();
        const normalized = raw.length > 0 ? raw : '0';
        if (!/^(?:0[xX])?[0-9A-Fa-f]+$/.test(normalized)) {
          return {
            ok: false,
            value: 0,
            error: 'utilisez une valeur hexadécimale valide, par exemple 0x77'
          };
        }
        const parsed = Number.parseInt(normalized, 16);
        if (!Number.isFinite(parsed)) {
          return {
            ok: false,
            value: 0,
            error: 'utilisez une valeur hexadécimale valide, par exemple 0x77'
          };
        }
        return { ok: true, value: parsed };
      }
      if (typeof rawValue === 'number' && Number.isFinite(rawValue)) {
        return { ok: true, value: kind === 'float' ? rawValue : Math.trunc(rawValue) };
      }
      const raw = String(rawValue ?? '').trim();
      if (kind === 'float') {
        const parsed = Number.parseFloat(raw);
        return { ok: true, value: Number.isFinite(parsed) ? parsed : 0 };
      }
      const parsed = Number.parseInt(raw, 10);
      return { ok: true, value: Number.isFinite(parsed) ? parsed : 0 };
    }

    function parseConfigNumericValue(rawValue, kind, displayFormat) {
      const parsed = parseConfigNumericValueDetailed(rawValue, kind, displayFormat);
      return parsed.value;
    }

    function setConfigFieldValidationState(inputEl, ok, message) {
      if (!inputEl) return ok;
      const row = inputEl.closest('.control-row');
      const validationMessage = ok ? '' : String(message || 'Valeur invalide');
      if (typeof inputEl.setCustomValidity === 'function') {
        inputEl.setCustomValidity(validationMessage);
      }
      if (ok) {
        inputEl.removeAttribute('aria-invalid');
        inputEl.removeAttribute('title');
      } else {
        inputEl.setAttribute('aria-invalid', 'true');
        inputEl.setAttribute('title', validationMessage);
      }
      if (row) {
        row.classList.toggle('is-invalid', !ok);
      }
      return ok;
    }

    // Same rules as ioMqttTopicValid() and IOMqttInputConfig::TopicSize.
    const ioMqttTopicMaxBytes = 127;
    function configMqttTopicError(inputEl) {
      if (inputEl.dataset.key !== 'mqtt_topic' || !/^io\/input\//.test(inputEl.dataset.module || '')) return '';
      const topic = String(inputEl.value || '');
      const bytes = new TextEncoder().encode(topic).length;
      if (bytes > ioMqttTopicMaxBytes) {
        return tr('io.mqttTopic.tooLong', 'topic trop long : {count} caractères, {max} maximum')
          .replace('{count}', String(bytes)).replace('{max}', String(ioMqttTopicMaxBytes));
      }
      if (/[+#]/.test(topic) || topic.startsWith('$')) {
        return tr('io.mqttTopic.invalid', 'topic refusé : pas de + ni de #, et pas de $ au début');
      }
      return '';
    }

    function validateConfigFieldValue(inputEl, options) {
      const opts = options || {};
      if (!inputEl) return true;
      if (inputEl.dataset.validationError) return setConfigFieldValidationState(inputEl, false, inputEl.dataset.validationError);
      const kind = String(inputEl.dataset.kind || '').trim();
      const displayFormat = String(inputEl.dataset.format || '').trim();
      const topicError = configMqttTopicError(inputEl);
      if (topicError) return setConfigFieldValidationState(inputEl, false, topicError);
      if ((kind !== 'int' && kind !== 'float') || displayFormat !== 'hex') {
        return setConfigFieldValidationState(inputEl, true, '');
      }
      const parsed = parseConfigNumericValueDetailed(inputEl.value, kind, displayFormat);
      const ok = setConfigFieldValidationState(inputEl, !!parsed.ok, parsed.error || '');
      if (!ok && !opts.silent && typeof inputEl.reportValidity === 'function') {
        inputEl.reportValidity();
      }
      return ok;
    }

    function readConfigFieldValueStrict(inputEl) {
      if (!inputEl) return null;
      if (inputEl.dataset.validationError) throw new Error(inputEl.dataset.validationError);
      const topicError = configMqttTopicError(inputEl);
      if (topicError) {
        validateConfigFieldValue(inputEl);
        throw new Error(String(inputEl.dataset.label || inputEl.dataset.key) + ' : ' + topicError);
      }
      const kind = String(inputEl.dataset.kind || '').trim();
      const displayFormat = String(inputEl.dataset.format || '').trim();
      if ((kind === 'int' || kind === 'float') && displayFormat === 'hex') {
        const parsed = parseConfigNumericValueDetailed(inputEl.value, kind, displayFormat);
        if (!parsed.ok) {
          validateConfigFieldValue(inputEl);
          const label = String(inputEl.dataset.label || inputEl.dataset.key || 'champ').trim();
          throw new Error(label + ' : ' + parsed.error);
        }
        return parsed.value;
      }
      return readConfigFieldValue(inputEl);
    }

    function updatePrimaryCfgApplyState() {
      if (!flowCfgApplyBtn) return;
      if (flowCfgApplyBtn.hidden) {
        flowCfgApplyBtn.disabled = true;
        flowCfgApplyBtn.removeAttribute('title');
        return;
      }
      const fields = flowCfgFields ? Array.from(flowCfgFields.querySelectorAll('[data-key]')) : [];
      let hasDirty = false;
      let hasInvalid = false;
      fields.forEach((el) => {
        if (!el || typeof el !== 'object') return;
        if (el.dataset.runtimeHidden === '1' || el.dataset.tftDisabled === '1') return;
        if (!validateConfigFieldValue(el, { silent: true })) {
          hasInvalid = true;
        }
        if (configFieldIsDirty(el)) {
          hasDirty = true;
        }
      });
      flowCfgApplyBtn.disabled = !hasDirty || hasInvalid;
      if (hasInvalid) {
        flowCfgApplyBtn.title = 'Corrigez les champs invalides avant application';
      } else if (!hasDirty) {
        flowCfgApplyBtn.title = 'Aucun changement a appliquer';
      } else {
        flowCfgApplyBtn.title = 'Appliquer les changements';
      }
    }

    function configNumericKind(doc, value) {
      const typeName = String((doc && doc.type) || '').trim().toLowerCase();
      if (typeName === 'float' || typeName === 'double') {
        return 'float';
      }
      if (typeName === 'int32' || typeName === 'uint16' || typeName === 'uint8') {
        return 'int';
      }
      if (typeName === 'bool' || typeName === 'boolean') {
        return 'bool';
      }
      if (typeof value === 'number') {
        return Number.isInteger(value) ? 'int' : 'float';
      }
      if (typeof value === 'boolean') {
        return 'bool';
      }
      return 'string';
    }

    function configNumericConstraint(doc, name) {
      if (!doc || typeof doc !== 'object') return null;
      const parsed = Number(doc[name]);
      return Number.isFinite(parsed) ? parsed : null;
    }

    function configFieldNormalizedInitialValue(doc, value) {
      const numericKind = configNumericKind(doc, value);
      if (numericKind === 'int' || numericKind === 'float') {
        const displayFormat = (doc && typeof doc.display_format === 'string') ? doc.display_format : '';
        return parseConfigNumericValue(value, numericKind, displayFormat);
      }
      return value;
    }

    function ioBindingResolutionLabel(row) {
      const reason = tr('io.binding.' + row.binding_reason, row.binding_reason || '-');
      return row.binding_restart_required
        ? reason + ' · ' + tr('io.binding.restartRequired', 'Redémarrage requis')
        : reason;
    }

    function configConditionMatches(condition, value) {
      if (!condition || typeof condition !== 'object') return true;
      // Backward compatible equality and "not equal" for modes such as
      // Modbus TCP -> Aucun where additional RS485 fields must disappear.
      const matches = (expected) => typeof expected === 'string'
        ? String(value) === expected
        : Number(value) === Number(expected);
      if (Object.prototype.hasOwnProperty.call(condition, 'not_equals')) {
        return !matches(condition.not_equals);
      }
      return matches(condition.equals);
    }

    function configIsBindingPortField(doc) {
      return Boolean(doc && doc.binding_port_field === true);
    }

    function configNormalizeBindingPortSelectValue(value) {
      const current = String(value ?? '').trim();
      return (current.length === 0 || current === '65535') ? '0' : current;
    }

    function configDocFor(moduleName, key, extraSources) {
      const k = String(key || '').trim();
      const candidates = cfgDocPathCandidates(moduleName);
      if (candidates.length === 0 || !k) return null;

      const sources = [];
      if (Array.isArray(extraSources)) {
        extraSources.forEach((src) => {
          const normalized = normalizeDocSource(src);
          if (normalized) sources.push(normalized);
        });
      }
      cfgDocSources.forEach((src) => {
        const normalized = normalizeDocSource(src);
        if (normalized) sources.push(normalized);
      });

      let merged = null;
      for (const source of sources) {
        const docs = source.docs;
        const wildcard = docs['*/' + k];
        if (wildcard && typeof wildcard === 'object') {
          merged = Object.assign(merged || {}, wildcard);
        }
        candidates.forEach((candidate) => {
          const exact = docs[candidate + '/' + k];
          if (exact && typeof exact === 'object') {
            merged = Object.assign(merged || {}, exact);
          }
        });
      }
      return enrichResolvedDoc(merged, sources);
    }

    function configPathMeta(pathValue) {
      const candidates = cfgDocPathCandidates(pathValue);
      if (candidates.length === 0) return null;
      const sources = [];
      for (const src of cfgDocSources) {
        const normalized = normalizeDocSource(src);
        if (!normalized) continue;
        sources.push(normalized);
      }
      let merged = null;
      for (const normalized of sources) {
        candidates.forEach((candidate) => {
          const exact = normalized.docs[candidate];
          if (exact && typeof exact === 'object') {
            merged = Object.assign(merged || {}, exact);
          }
        });
      }
      return enrichResolvedDoc(merged, sources);
    }

    function isConfigPathHidden(pathValue) {
      // Same metadata is used by the Nextion generator.
      const displayPath = nettoyerNomFlowCfg(pathValue);
      const storePath = String(cfgStorePathFromDisplayPath(displayPath) || '');
      if (cfgTreeHiddenBranches.some((hidden) =>
        [displayPath, storePath].some((path) => cfgPathHasPrefix(path, hidden)))) return true;
      const meta = configPathMeta(pathValue);
      return !!(meta && meta.hidden === true);
    }

    function flowCfgApplyPerFieldEnabled(moduleName) {
      const meta = configPathMeta(moduleName);
      return !!(meta && meta.apply_per_field === true);
    }

    function isDigitalInputConfigModule(moduleName) {
      const modulePath = String(moduleName || '').trim().toLowerCase().replace(/\/+$/, '');
      return /^io\/input\/i\d{2}$/.test(modulePath);
    }

    function normalizeDigitalInputConfigKey(moduleName, key) {
      const rawKey = String(key || '').trim().toLowerCase();
      if (!rawKey) return '';
      const modulePath = String(moduleName || '').trim().toLowerCase().replace(/\/+$/, '');
      if (modulePath && rawKey.startsWith(modulePath + '/')) {
        return rawKey.slice(modulePath.length + 1);
      }
      const slashIdx = rawKey.lastIndexOf('/');
      return slashIdx >= 0 ? rawKey.slice(slashIdx + 1) : rawKey;
    }

    function parseDigitalInputModeValue(rawValue) {
      if (typeof rawValue === 'number' && Number.isFinite(rawValue)) return rawValue;
      const txt = String(rawValue ?? '').trim().toLowerCase();
      if (!txt) return NaN;
      if (txt === '0') return 0;
      if (txt === '1') return 1;
      if (txt === '2' || /^2\s*\|/.test(txt)) return 2;
      if (txt.includes('debit instantane') || txt.includes('débit instantané') ||
          txt.includes('instantaneous flow')) return 2;
      if (txt.includes('etat')) return 0;
      if (txt.includes('compteur')) return 1;
      return NaN;
    }

    function isCounterModeOnlyConfigField(moduleName, key, doc) {
      if (!isDigitalInputConfigModule(moduleName)) return false;
      if (doc && doc.counter_only === true) return true;
      const cleanKey = normalizeDigitalInputConfigKey(moduleName, key);
      if (!cleanKey || cleanKey === 'mode') return false;
      if (['counter_total','edge_mode','counter_debounce_us','counter_reset'].includes(cleanKey)) return true;
      if (/^i\d{2}_(?:c0|prec)$/.test(cleanKey)) return true;
      const helpTxt = String((doc && doc.help) || '').toLowerCase();
      if (!helpTxt) return false;
      return helpTxt.includes('mode compteur') || helpTxt.includes('compteur d\'impulsion');
    }

    function resetPrimaryCfgEditor(message) {
      flowCfgFields.innerHTML = '';
      flowCfgApplyBtn.hidden = false;
      flowCfgApplyBtn.disabled = true;
      if (message) {
        flowCfgStatus.textContent = message;
      }
    }

    function resetFlowCfgEditor(message) {
      flowCfgCurrentModule = '';
      flowCfgCurrentData = {};
      ++flowCfgLoadId;
      flowCfgPoolSections = [];
      flowCfgCurrentPdmExtension = null;
      resetPrimaryCfgEditor(message);
    }

    function storeConfigFieldInitialValue(el, value) {
      if (!el) return;
      el.dataset.initialValue = JSON.stringify(value);
    }

    function readConfigFieldValue(el) {
      if (!el) return null;
      const kind = String(el.dataset.kind || '').trim();
      const displayFormat = String(el.dataset.format || '').trim();
      if (kind === 'bool') {
        if (el.tagName === 'SELECT') {
          const raw = String(el.value ?? '').trim().toLowerCase();
          return raw === 'true' || raw === '1' || raw === 'on';
        }
        return !!el.checked;
      }
      if (kind === 'int' || kind === 'float') {
        return parseConfigNumericValue(el.value, kind, displayFormat);
      }
      const masked = el.dataset.masked === '1';
      const raw = String(el.value ?? '');
      if (masked && raw.length === 0) {
        try {
          return JSON.parse(el.dataset.initialValue || 'null');
        } catch (err) {
          return '';
        }
      }
      return raw;
    }

    function configFieldIsDirty(el) {
      if (!el) return false;
      let initialValue = null;
      try {
        initialValue = JSON.parse(el.dataset.initialValue || 'null');
      } catch (err) {
        initialValue = null;
      }
      return JSON.stringify(readConfigFieldValue(el)) !== JSON.stringify(initialValue);
    }

    function flowCfgLocalApplyMessage(message) {
      return String(message || '').trim() || tr('cfg.apply.busy', 'Application de la configuration en cours...');
    }

    function flowCfgSetControlsLocked(locked) {
      const page = document.getElementById('page-control');
      if (!page) return;
      if (locked) {
        closeAnchoredPopover();
      }
      const nodes = page.querySelectorAll('.cfg-tree button,.control-fields input,.control-fields select,.control-fields textarea,.dependency-mask-trigger,.control-field-apply,.ha-discovery-refresh,#flowCfgApply,#flowCfgRefresh,#flowCfgReset');
      nodes.forEach((node) => {
        if (!node) return;
        if (locked) {
          if (!Object.prototype.hasOwnProperty.call(node.dataset, 'cfgApplyPrevDisabled')) {
            node.dataset.cfgApplyPrevDisabled = node.disabled ? '1' : '0';
          }
          node.disabled = true;
          return;
        }
        if (!Object.prototype.hasOwnProperty.call(node.dataset, 'cfgApplyPrevDisabled')) return;
        node.disabled = node.dataset.cfgApplyPrevDisabled === '1';
        delete node.dataset.cfgApplyPrevDisabled;
      });
    }

    function setFlowCfgLocalApplyBusy(active, message) {
      flowCfgLocalApplyBusyDepth = Math.max(0, flowCfgLocalApplyBusyDepth + (active ? 1 : -1));
      const busy = flowCfgLocalApplyBusyDepth > 0;
      const text = flowCfgLocalApplyMessage(message);
      const page = document.getElementById('page-control');
      if (page) {
        page.classList.toggle('is-config-applying', busy);
        page.setAttribute('aria-busy', busy ? 'true' : 'false');
      }
      if (flowCfgApplyBusy) {
        flowCfgApplyBusy.hidden = !busy;
        const label = flowCfgApplyBusy.querySelector('span:last-child');
        if (label) label.textContent = text;
      }
      if (flowCfgStatus && busy) {
        flowCfgStatus.textContent = text;
      }
      if (flowCfgApplyBtn) {
        if (busy) {
          if (!flowCfgApplyBtnSavedText) flowCfgApplyBtnSavedText = flowCfgApplyBtn.textContent || '';
          flowCfgApplyBtn.classList.add('is-pending');
          flowCfgApplyBtn.textContent = tr('cfg.apply.busyShort', 'Application...');
        } else {
          flowCfgApplyBtn.classList.remove('is-pending');
          if (flowCfgApplyBtnSavedText) {
            flowCfgApplyBtn.textContent = flowCfgApplyBtnSavedText;
            flowCfgApplyBtnSavedText = '';
          }
        }
      }
      flowCfgSetControlsLocked(busy);
      if (!busy) {
        updatePrimaryCfgApplyState();
        document.querySelectorAll('.control-field-apply').forEach((button) => {
          const row = button && button.closest('.control-row');
          const input = row && row.querySelector('input.control-input,select.control-input,textarea.control-input');
          if (input) updateControlFieldApplyState(input, button);
        });
      }
    }

    function updateControlFieldApplyState(inputEl, applyBtn) {
      if (!inputEl || !applyBtn) return;
      const valid = validateConfigFieldValue(inputEl, { silent: true });
      const dirty = configFieldIsDirty(inputEl);
      const busy = flowCfgLocalApplyBusyDepth > 0;
      applyBtn.disabled = busy || inputEl.disabled || !dirty || !valid;
      applyBtn.classList.toggle('is-dirty', dirty && valid);
      if (!busy) applyBtn.classList.remove('is-pending');
      applyBtn.title = !valid
        ? 'Corrigez ce champ avant application'
        : (busy ? tr('cfg.apply.busy', 'Application de la configuration en cours...') : (dirty ? 'Appliquer ce changement' : 'Aucun changement a appliquer'));
      applyBtn.setAttribute('aria-label', applyBtn.title);
      const row = inputEl.closest('.control-row');
      if (row) row.classList.toggle('is-dirty', dirty);
    }

    function buildFlowCfgSingleFieldPatchJson(moduleName, inputEl) {
      if (!moduleName || !inputEl) throw new Error('champ non disponible');
      const key = String(inputEl.dataset.key || '').trim();
      if (!key) throw new Error('cle de configuration absente');
      const targetModule = nettoyerNomFlowCfg(inputEl.dataset.module || moduleName);
      if (!targetModule) throw new Error('branche de configuration absente');
      const patch = {};
      patch[targetModule] = {
        [key]: readConfigFieldValueStrict(inputEl)
      };
      return JSON.stringify(patch);
    }

    let flowCfgOutputOptions = [];
    function buildPoolDriverEditor(value, moduleName, help) {
      const slot = dependencyMaskSlotFromModule(moduleName);
      const outputChoices = (analog) => flowCfgOutputOptions.filter(item => item.analog === analog)
        .map(item => [item.id, item.name || poolLogicDeviceSlotRef(item.id)]);

      const root = document.createElement('div');
      root.className = 'pool-driver-editor';
      const stored = document.createElement('input');
      stored.type = 'hidden'; stored.className = 'control-input'; stored.value = String(value);
      root.appendChild(stored);
      let config;
      try { config = JSON.parse(value); } catch (_) { config = null; }
      if (!config || typeof config !== 'object' || Array.isArray(config)) {
        const recovery = document.createElement('textarea');
        recovery.value = String(value); recovery.setAttribute('aria-label', 'Configuration équipement');
        recovery.addEventListener('input', () => {
          stored.value = recovery.value; stored.dispatchEvent(new Event('input', { bubbles: true }));
        });
        root.appendChild(recovery);
        return { element: root, input: stored };
      }
      const previousRelayOutput = config.kind === 0 ? config.outputs?.[0] : null;
      const modeNames = [tr('output.relayMode', 'Relais (marche/arrêt)'), tr('pool.driver.discrete','Vitesses par sorties'),
        tr('pool.driver.analog','Sortie analogique'), 'RS485', tr('output.mqtt', 'MQTT externe')];
      const selectors = document.createElement('div');
      const relayLabel = document.createElement('label');
      relayLabel.className = 'pool-relay-choice';
      const relay = document.createElement('input');
      relay.type = 'checkbox'; relay.checked = config.kind !== 0 && config.mirror === true;
      relay.dataset.relay = 'true';
      const relayText = document.createElement('span');
      relayLabel.append(relay, relayText);
      if (help) help.setAttribute('aria-live', 'polite');
      const modeLabel = document.createElement('label');
      modeLabel.textContent = tr('output.additional', 'Mode de pilotage');
      const mode = document.createElement('select');
      mode.className = 'control-input'; mode.dataset.driverKind = 'true';
      modeNames.forEach((name, index) => mode.add(new Option(name, String(index))));
      mode.value = String(config.kind);
      modeLabel.appendChild(mode);
      selectors.className = 'pool-driver-selectors';
      selectors.append(modeLabel, relayLabel);
      root.appendChild(selectors);
      const controls = document.createElement('div');
      controls.className = 'pool-driver-settings';
      root.appendChild(controls);
      root.settings = controls;
      const validateSelection = () => {
        let error = '';
        if (config.mirror && root.dataset.connected === 'false')
          error = tr('output.needPort', 'Choisissez un port physique pour le relais témoin de marche.');
        if (config.mirror && root.dataset.pulse === 'true')
          error = tr('output.noPulse', 'Désactivez les impulsions pour utiliser le relais comme témoin de marche.');
        stored.dataset.validationError = error || root.modeError || '';
        mode.setCustomValidity(error);
        return !error;
      };
      root.validateSelection = validateSelection;
      const describeControl = () => {
        if (config.kind !== 0 && !relay.checked)
          return modeNames[config.kind] + ' — ' + tr('output.otherOnly', 'Le relais témoin est facultatif.');
        switch (config.kind) {
          case 1: return tr('output.discreteHelp', 'Chaque sortie correspond à une vitesse. Le relais s’active quand Flow.io active l’une de ces sorties.');
          case 2: return tr('output.analogHelp', 'La sortie analogique règle la consigne. Le relais s’active lorsque Flow.io applique la commande de marche.');
          case 3: return tr('output.serialHelp', 'Flow.io pilote l’équipement par RS485. Le relais s’active uniquement quand l’équipement confirme qu’il est en marche.');
          case 4: return tr('output.mqttHelp', 'Flow.io pilote l’équipement par MQTT. Le relais s’active uniquement après confirmation de la marche et se désactive si le retour expire.');
          default: return tr('output.directHelp', 'Le relais commande directement la marche et l’arrêt de l’équipement.');
        }
      };
      const syncLayout = () => {
        relayLabel.hidden = config.kind === 0;
        hint.hidden = config.kind !== 4;
        relayText.textContent = tr('output.indicatorRelay', 'Utiliser le relais comme témoin de marche');
        if (help) help.textContent = describeControl();
        root.dataset.physical = String(config.kind === 0 || relay.checked);
        root.dataset.mode = String(config.kind);
        root.dataset.modeTitle = modeNames[config.kind];
        root.dispatchEvent(new Event('driver-layout'));
        validateSelection();
      };
      const hint = document.createElement('small');
      hint.textContent = tr('pool.driver.restart', 'Réglages MQTT appliqués à chaud. Pour changer de topic ou passer du relais au MQTT et inversement, arrêtez l’équipement. Redémarrez après modification du câblage ou du bus série.');
      root.appendChild(hint);
      const commit = () => {
        validateSelection();
        stored.value = JSON.stringify(config);
        stored.dispatchEvent(new Event('input', { bubbles: true }));
      };
      const add = (object, key, label, fallback, choices = null, array = false) => {
        const row = document.createElement('label'); row.textContent = label;
        const input = document.createElement(choices ? 'select' : 'input');
        input.className = 'control-input';
        if (choices) choices.forEach(([v, text]) => {
          const option = document.createElement('option'); option.value = v; option.textContent = text;
          input.appendChild(option);
        });
        else { input.type = array ? 'text' : 'number'; input.step = 'any'; }
        const current = object[key] ?? fallback;
        input.value = array ? JSON.stringify(current) : String(typeof current === 'boolean' ? Number(current) : current);
        input.addEventListener('change', () => {
          let next;
          try {
            next = array ? JSON.parse(input.value) : Number(input.value);
            if (array ? !Array.isArray(next) : !Number.isFinite(next)) throw new Error();
            input.setCustomValidity('');
          } catch (_) { input.setCustomValidity(tr('pool.driver.invalid', 'Valeur invalide')); input.reportValidity(); return; }
          object[key] = typeof fallback === 'boolean' ? next === 1 : next;
          if (config.kind === 2 && ['minimum','maximum','gain','offset','off'].includes(key)) render();
          if (key === 'unit') render();
          commit();
        });
        row.appendChild(input); controls.appendChild(row);
        return input;
      };
      const applyRelay = () => {
        if (config.kind !== 0 && relay.checked) config.mirror = true;
        else delete config.mirror;
      };
      relay.addEventListener('change', () => {
        applyRelay();
        render(); commit();
      });
      mode.addEventListener('change', () => {
        const next = Number(mode.value);
        config.kind = next;
        for (const field of ['outputs','steps','unit','minimum','maximum','startup','dead_ms','gain',
                             'offset','off','flow_curve','verified_flow_grace_ms','serial'])
          delete config[field];
        if (next === 0) {
          config.outputs = [previousRelayOutput ?? slot];
          relay.checked = false;
        }
        if (next === 1) {
          config.steps = [1000, 2000, 3000];
          config.unit = 3;
          config.minimum = 1000; config.maximum = config.startup = 3000;
          config.outputs = config.steps.map(() => null);
        }
        if (next === 2) config.outputs = [null];
        if (next === 3) config.serial = { model: 0 };
        if (next === 4 && !config.mqtt) config.mqtt = {command_topic:'', state_topic:'', on:'ON', off:'OFF',
          state_key:'', state_on:'ON', state_off:'OFF', timeout_s:60};
        applyRelay();
        render(); commit();
      });
      const render = () => {
        controls.replaceChildren();
        root.modeError = '';
        stored.setCustomValidity('');
        delete stored.dataset.validationError;
        const choose = (index, label, analog) => {
          const options = outputChoices(analog).filter(([id]) => {
            if (!analog) return !(config.mirror && id === slot);
            const port = flowCfgOutputOptions.find(item => item.id === id);
            const convert = value => value * (config.gain ?? 0.1) + (config.offset ?? 0);
            return [config.off ?? 0, convert(config.minimum ?? 0), convert(config.maximum ?? 100)]
              .every(value => value >= port.min && value <= port.max);
          });
          const selected = config.outputs[index];
          const unavailable = selected != null && !options.some(([id]) => id === selected);
          if (unavailable)
            options.push([selected, tr('output.unavailable', 'Sortie indisponible')]);
          const input = add(config.outputs, index, label, '', [['', tr('output.choose', 'Choisir une sortie')], ...options]);
          input.options[0].disabled = true;
          if (unavailable) input.options[input.options.length - 1].disabled = true;
          input.required = true;
          const validate = () => {
            const invalid = config.outputs.some(id => id == null || !outputChoices(analog).some(([v]) => v === id) ||
              (!analog && config.mirror && id === slot)) || new Set(config.outputs).size !== config.outputs.length ||
              (unavailable && config.outputs[index] === selected);
            root.modeError = invalid ? tr('output.unique', 'Choisir des sorties distinctes') : '';
            validateSelection();
          };
          input.addEventListener('change', validate);
          validate();
        };
        if (config.kind === 0 && config.outputs?.[0] !== slot) {
          const legacy = document.createElement('small');
          const name = outputChoices(false).find(([id]) => id === config.outputs?.[0])?.[1];
          legacy.textContent = tr('output.custom', 'Affectation personnalisée conservée') + ' · ' +
            (name || tr('output.unavailable', 'Sortie indisponible'));
          controls.appendChild(legacy);
        }
        if (config.kind === 2) choose(0, tr('pool.driver.analog','Sortie analogique'), true);
        if (config.kind === 1) {
          config.steps.forEach((speed, index) => {
            add(config.steps, index, (config.unit === 3 ? 'RPM' : '%') + ' · ' + (index + 1), speed);
            choose(index, tr('output.speed', 'Sortie vitesse') + ' ' + (index + 1), false);
          });
          const count = document.createElement('select');
          count.setAttribute('aria-label', tr('output.count', 'Nombre de vitesses'));
          for (let i = 1; i <= 6; i++) count.add(new Option(String(i), String(i)));
          count.value = String(config.steps.length);
          count.onchange = () => {
            const size = Number(count.value);
            while (config.steps.length < size) {
              config.steps.push(config.steps.at(-1) + 1);
              config.outputs.push(null);
            }
            config.steps.length = config.outputs.length = size;
            render(); commit();
          };
          controls.appendChild(count);
          add(config, 'dead_ms', tr('pool.driver.dead','Temps mort (ms)'), 250);
        }
        if (config.kind === 1 || config.kind === 2) {
          add(config, 'unit', tr('pool.driver.unit','Unité'), 0, [[0,tr('pool.driver.speed','Vitesse (%)')],[1,tr('pool.driver.power','Puissance (%)')],[2,'°C'],[3,'RPM']]);
          add(config, 'minimum', 'Minimum', 0); add(config, 'maximum', 'Maximum', 100);
          add(config, 'startup', tr('pool.driver.startup','Consigne au démarrage'), 100);
          add(config, 'flow_curve', tr('pool.driver.flow','Courbe débit : [[consigne, L/h], …]'), [], null, true);
        }
        if (config.kind === 2) {
          add(config, 'gain', tr('pool.driver.gain','Gain de conversion'), 0.1);
          add(config, 'offset', 'Offset', 0); add(config, 'off', tr('pool.driver.off','Valeur à l’arrêt'), 0);
        }
        if (config.kind === 3) {
          const row = document.createElement('label');
          row.textContent = tr('pool.driver.model', 'Modèle d’équipement');
          const model = document.createElement('select');
          model.className = 'control-input';
          model.required = true;
          const options = [['', tr('pool.driver.chooseModel', 'Choisir un modèle')],
            [1, 'Aquagem iSAVER X 1100'], [2, 'Polytropic IVS/IVN/IVP/IVR (>2018)'],
            [3, 'Aquagem InverPro IP30S (V1)'], [4, 'Aquagem InverPro IP30S (V1.5)'],
            [5, 'Speck BADU VS'],
            [6, 'Emaux SPV/EPV'],
            [7, 'PAC PHNIX PC1002/PC1004, prise CN13'],
            [8, 'PAC Fairland InverX / Inverter Plus']];
          options.forEach(([value, label]) => {
            const option = document.createElement('option');
            option.value = String(value); option.textContent = label; model.appendChild(option);
          });
          if (config.serial?.model === 2)
            add(config, 'verified_flow_grace_ms', tr('pool.driver.flowGrace', 'Maintien avec protection débit vérifiée (ms, 0 = désactivé)'), 0);
          const custom = config.serial && !('model' in config.serial);
          if (custom) model.add(new Option(tr('output.profile', 'Profil personnalisé'), 'custom'));
          model.value = custom ? 'custom' : config.serial?.model ? String(config.serial.model) : '';
          const validateModel = () => {
            const error = model.value ? '' : tr('pool.driver.chooseModel', 'Choisir un modèle');
            root.modeError = error;
            validateSelection();
            model.setCustomValidity(error);
          };
          validateModel();
          model.addEventListener('change', () => {
            if (!model.value) { validateModel(); stored.dispatchEvent(new Event('input', { bubbles: true })); return; }
            if (model.value === 'custom') return;
            config.serial = { model: Number(model.value) };
            delete config.verified_flow_grace_ms;
            ['unit', 'minimum', 'maximum', 'startup', 'outputs', 'steps', 'dead_ms',
             'gain', 'offset', 'off', 'flow_curve'].forEach(key => delete config[key]);
            validateModel(); commit(); render();
          });
          row.appendChild(model); controls.appendChild(row);
        }
        if (config.kind === 4) {
          const m = config.mqtt || (config.mqtt = {});
          const fields = {};
          const validate = () => {
            const same = m.command_topic === m.state_topic || m.on === m.off || m.state_on === m.state_off;
            const invalid = Object.values(fields).some(field => !field.validity.valid);
            root.modeError = invalid ? tr('output.mqttRequired', 'Vérifier les champs MQTT.') :
              same ? tr('output.mqttDistinct', 'Utiliser deux topics distincts et des valeurs ON/OFF différentes.') : '';
            validateSelection();
          };
          const text = (key, label, initial, max, placeholder) => {
            const row = document.createElement('label');
            row.textContent = label;
            const input = document.createElement('input');
            input.className = 'control-input'; input.dataset.mqtt = key;
            input.required = key !== 'state_key';
            input.value = m[key] ?? initial;
            input.placeholder = placeholder || initial;
            if (key === 'timeout_s') { input.type = 'number'; input.min = 1; input.max = 86400; input.step = 1; }
            else input.maxLength = max;
            fields[key] = input;
            const isTopic = key.endsWith('_topic');
            const normalize = value => isTopic ? value.replace(/\/+$/, '') : value;
            const check = () => {
              const value = normalize(input.value);
              const invalid = isTopic && (!value || /^[\s$]|[+#]|\s$/.test(value));
              input.setCustomValidity(invalid || (max && new TextEncoder().encode(value).length > max)
                ? tr('pool.driver.invalid', 'Valeur invalide') : '');
            };
            const update = () => {
              // Keep separators editable while typing, even when saving with Enter.
              const value = normalize(input.value);
              m[key] = key === 'timeout_s' ? Number(value) : value;
              check(); validate(); commit();
            };
            check();
            input.addEventListener('input', update);
            if (isTopic) input.addEventListener('blur', () => {
              if (input.value.endsWith('/')) {
                input.value = normalize(input.value);
                update();
              }
            });
            row.appendChild(input); controls.appendChild(row);
          };
          text('command_topic', tr('output.mqttCommand','Topic de commande'), '', 63, 'pool/pump/set');
          text('state_topic', tr('output.mqttState','Topic de retour'), '', 63, 'pool/pump/state');
          text('on', tr('output.mqttOn','Message ON (texte ou JSON)'), 'ON', 95);
          text('off', tr('output.mqttOff','Message OFF (texte ou JSON)'), 'OFF', 95);
          text('state_key', tr('output.mqttKey','Clé JSON du retour (vide : texte brut)'), '', 31, 'state');
          text('timeout_s', tr('output.mqttTimeout','Expiration du retour (s)'), 60);
          text('state_on', tr('output.mqttStateOn','Valeur de retour ON'), 'ON', 31);
          text('state_off', tr('output.mqttStateOff','Valeur de retour OFF'), 'OFF', 31);
          const help = document.createElement('small');
          help.style.gridColumn = '1 / -1';
          help.textContent = tr('output.mqttFeedback', 'L’équipement doit envoyer régulièrement son état. Si le délai expire, Flow.io demande son arrêt.');
          controls.appendChild(help);
          validate();
        }
        syncLayout();
      };
      root.dependencyControls = (container, mask) => {
        container.replaceChildren();
        for (const option of flowCfgPoolDeviceOptions || []) {
          const id = Number(option.value);
          if (!(mask & (1 << id))) continue;
          const rule = config.dependencies?.find(r => r[0] === id) ||
            [id, config.dependency_minimum ?? 0, config.dependency_confirmed ?? false];
          const update = () => {
            config.dependencies = [...(config.dependencies || []).filter(r => r[0] !== id), rule];
            commit();
          };
          const group = document.createElement('div');
          group.className = 'output-rule';
          group.setAttribute('role', 'group');
          const name = document.createElement('strong');
          name.textContent = dependencyMaskOptionLabel(option);
          group.setAttribute('aria-label', name.textContent);
          group.appendChild(name);
          if (option.kind !== 0 && option.kind !== 4) {
            const label = document.createElement('label');
            label.textContent = tr('output.minimum', 'Consigne minimale') + ' (' + ['%', '%', '°C', 'RPM'][option.unit] + ') ';
            const level = document.createElement('input');
            level.type = 'number'; level.step = 'any'; level.value = rule[1]; level.required = true;
            level.onchange = () => {
              if (!level.reportValidity()) { level.value = rule[1]; return; }
              rule[1] = level.valueAsNumber; update();
            };
            label.appendChild(level); group.appendChild(label);
          }
          const label = document.createElement('label');
          label.textContent = tr('output.confirmed', 'Retour de fonctionnement confirmé requis');
          buildFlowSwitch({
            host: label, label: label.textContent, checked: Boolean(rule[2]), disabled: !option.readback,
            onChange: checked => { rule[2] = checked; update(); }
          });
          group.appendChild(label); container.appendChild(group);
        }
      };
      render();
      return { element: root, input: stored };
    }

    function buildConfigAction(doc) {
      const wrap = document.createElement('div');
      const button = document.createElement('button');
      button.type = 'button';
      button.className = 'secondary';
      button.textContent = doc.label;
      const status = document.createElement('span');
      status.className = 'control-help';
      status.setAttribute('role', 'status');
      const action = doc.action;
      button.addEventListener('click', async () => {
        if (button.disabled || !window.confirm(cfgDocTr(action.confirmation_t, doc.help))) return;
        button.disabled = true;
        status.textContent = cfgDocTr('config.action.pending', 'En cours…');
        try {
          // An action may be destructive: never automatically replay its POST.
          const response = await fetch(action.endpoint, {
            method: 'POST',
            body: new URLSearchParams(action.params || {}),
            cache: 'no-store'
          });
          const result = await response.json();
          if (!response.ok || !result || result.ok !== true) throw new Error('Action failed');
          status.textContent = cfgDocTr(action.success_t, 'Action effectuée et sauvegardée.');
        } catch (error) {
          status.textContent = cfgDocTr('config.action.failed',
            'Action non confirmée. Vérifiez la valeur du compteur avant de réessayer.');
        } finally {
          button.disabled = false;
        }
      });
      wrap.appendChild(button);
      wrap.appendChild(status);
      return wrap;
    }

    // This is a one-shot runtime editor, not a ConfigStore variable.
    // Never assign data-key: the numeric count is saved through io.counter.set,
    // independently of the ordinary /api/flowcfg/apply configuration patch.
    function buildCounterValueField(moduleName) {
      const match = String(moduleName || '').trim().toLowerCase().match(/^io\/input\/i(\d{2})$/);
      if (!match || Number(match[1]) >= 16) return null;
      const ioId = 64 + Number(match[1]);

      const row = document.createElement('div');
      row.className = 'control-row control-row-counter-value';
      const labelWrap = document.createElement('div');
      labelWrap.className = 'control-label-wrap';
      const label = document.createElement('span');
      label.className = 'control-label';
      label.textContent = tr('cfg.counter.value.title', 'Valeur du Compteur');
      const help = document.createElement('span');
      help.className = 'control-help';
      help.textContent = tr('cfg.counter.value.help',
        'Cumul brut d’impulsions. Valeur chargée une fois à l’ouverture, sans rafraîchissement automatique.');
      labelWrap.appendChild(label);
      labelWrap.appendChild(help);

      const wrap = document.createElement('div');
      wrap.className = 'control-value-wrap control-value-wrap-counter';
      const input = document.createElement('input');
      input.type = 'text';
      input.inputMode = 'numeric';
      input.autocomplete = 'off';
      input.className = 'control-input';
      input.setAttribute('aria-label', label.textContent);
      input.disabled = true;
      const button = document.createElement('button');
      button.type = 'button';
      button.className = 'secondary';
      button.textContent = tr('cfg.counter.value.apply', 'Enregistrer');
      button.disabled = true;
      const status = document.createElement('span');
      status.className = 'control-help counter-value-status';
      status.setAttribute('role', 'status');
      status.textContent = tr('cfg.counter.value.loading', 'Lecture du compteur…');
      wrap.appendChild(input);
      wrap.appendChild(button);
      wrap.appendChild(status);
      row.appendChild(labelWrap);
      row.appendChild(wrap);

      // JavaScript Number would silently round integers above 2^53.
      // Keep every decimal digit as text, up to the uint64 maximum.
      const normalizedCount = (raw) => {
        const text = String(raw ?? '').trim();
        if (!/^\d{1,20}$/.test(text)) return null;
        const value = text.replace(/^0+(?=\d)/, '');
        if (value.length === 20 && value > '18446744073709551615') return null;
        return value;
      };
      let loadedValue = null;
      let busy = false;
      const updateButton = () => {
        const value = normalizedCount(input.value);
        const dirty = value !== null && loadedValue !== null && value !== loadedValue;
        button.disabled = busy || !dirty || input.disabled;
        row.classList.toggle('is-dirty', dirty);
        input.setAttribute('aria-invalid', input.value.trim() !== '' && value === null ? 'true' : 'false');
      };
      input.addEventListener('input', updateButton);
      input.addEventListener('change', updateButton);

      button.addEventListener('click', async () => {
        const next = normalizedCount(input.value);
        if (busy || button.disabled || next === null || next === loadedValue) return;
        if (!window.confirm(tr('cfg.counter.value.confirm',
          'Remplacer le cumul actuel par la valeur saisie ?') + ' ' + next)) return;
        busy = true;
        input.disabled = true;
        updateButton();
        status.textContent = tr('cfg.counter.value.saving', 'Enregistrement…');
        try {
          const response = await fetch('/api/io/counter/set', {
            method: 'POST',
            body: new URLSearchParams({ id: String(ioId), value: next }),
            cache: 'no-store'
          });
          const result = await response.json();
          if (!response.ok || !result || result.ok !== true) throw new Error('counter_set_failed');
          const saved = normalizedCount(result.value);
          if (saved === null) throw new Error('invalid_counter_response');
          loadedValue = saved;
          input.value = saved;
          status.textContent = tr('cfg.counter.value.saved', 'Valeur enregistrée et sauvegardée.');
        } catch (_) {
          status.textContent = tr('cfg.counter.value.saveFailed',
            'Échec de l’enregistrement. Vérifiez la valeur avant de réessayer.');
        } finally {
          busy = false;
          input.disabled = false;
          updateButton();
        }
      });

      // Only this initial GET is performed. No timer, polling or live subscription.
      (async () => {
        try {
          const response = await fetch('/api/io/counter/value?id=' + ioId, { cache: 'no-store' });
          const result = await response.json();
          if (!response.ok || !result || result.ok !== true) throw new Error('counter_unavailable');
          const current = normalizedCount(result.value);
          if (current === null) throw new Error('invalid_counter_value');
          if (!row.isConnected) return;
          loadedValue = current;
          input.value = current;
          input.disabled = false;
          status.textContent = '';
          updateButton();
        } catch (_) {
          if (row.isConnected) status.textContent = tr('cfg.counter.value.loadFailed',
            'Compteur indisponible. Rechargez la page après son activation.');
        }
      })();

      return { row, input };
    }

    function renderConfigFields(containerEl, moduleName, dataObj, options) {
      const opts = options || {};
      const appendMode = !!opts.append;
      if (!appendMode) {
        closeAnchoredPopover();
        containerEl.innerHTML = '';
      }
      const data = (dataObj && typeof dataObj === 'object') ? dataObj : {};
      const perFieldApply = !!opts.perFieldApply;
      const controlsPrimaryPane = !!opts.controlsPrimaryPane;
      const onApplyField = typeof opts.onApplyField === 'function' ? opts.onApplyField : null;
      const sectionTitle = String(opts.sectionTitle || '').trim();
      let modeFieldInputEl = null;
      const visibilityEntries = [];
      if (controlsPrimaryPane) {
        flowCfgApplyBtn.hidden = perFieldApply;
      }
      const keys = Object.keys(data).sort();
      const isLocalTft = String(moduleName || '').toLowerCase() === 'tft/s3';
      if (isLocalTft && keys.includes('enabled')) {
        keys.splice(keys.indexOf('enabled'), 1);
        keys.unshift('enabled');
      }
      if (moduleName === 'poollogic/refill' && keys.includes('fill_min_on_s')) {
        keys.unshift(...keys.splice(keys.indexOf('fill_min_on_s'), 1));
      }
      if (moduleName === 'poollogic/sensors') {
        // Each option sits right below its own sensor input.
        for (const reference of keys.filter(isPoolSensorReference)) {
          const options = poolSensorOptionKeys(keys, reference);
          for (const key of options) keys.splice(keys.indexOf(key), 1);
          keys.splice(keys.indexOf(reference) + 1, 0, ...options);
        }
      }
      if (String(moduleName || '').toLowerCase() === 'hmi/nextion') {
        const transport = keys.indexOf('transport');
        if (transport >= 0) {
          keys.splice(transport, 1);
          keys.unshift('transport');
        }
        const timeout = keys.indexOf('sleep_timeout');
        if (timeout >= 0 && keys.includes('motion_io_id')) {
          keys.splice(timeout, 1);
          keys.splice(keys.indexOf('motion_io_id'), 0, 'sleep_timeout');
        }
      }
      // Put the RS485 mode first; when set to "Aucun" the remainder of
      // the fields are hidden, making a disabled port a compact single row.
      if (/^network\/modbus-tcp\/(?:502|503|504)$/.test(String(moduleName || '').toLowerCase())) {
        const order = ['mode', 'device_id', 'baud', 'parity',
          'stop_bits', 'timeout_ms', 'error_mode'];
        keys.sort((left, right) => {
          const a = order.indexOf(left);
          const b = order.indexOf(right);
          return (a < 0 ? 99 : a) - (b < 0 ? 99 : b);
        });
      }
      if (sectionTitle && keys.length > 0) {
        const sectionEl = document.createElement('div');
        sectionEl.className = 'control-section-title';
        sectionEl.textContent = sectionTitle;
        containerEl.appendChild(sectionEl);

        const dividerEl = document.createElement('div');
        dividerEl.className = 'control-divider';
        containerEl.appendChild(dividerEl);
      }
      if (keys.length === 0) {
        if (appendMode) return;
        const row = document.createElement('div');
        row.className = 'control-row';
        const label = document.createElement('span');
        label.className = 'control-label';
        label.textContent = 'Aucun champ configurable dans cette branche.';
        row.appendChild(label);
        containerEl.appendChild(row);
        if (controlsPrimaryPane && !perFieldApply) {
          updatePrimaryCfgApplyState();
        }
        return;
      }

      for (const key of keys) {
        const value = data[key];
        const row = document.createElement('div');
        row.className = 'control-row';

        const doc = configDocFor(moduleName, key, []);
        const labelWrap = document.createElement('div');
        labelWrap.className = 'control-label-wrap';
        const label = document.createElement('span');
        label.className = 'control-label';
        label.textContent = (doc && typeof doc.label === 'string' && doc.label.length > 0) ? doc.label : key;
        labelWrap.appendChild(label);

        const helpTxt = (doc && typeof doc.help === 'string') ? doc.help : '';
        if (helpTxt.length > 0) {
          const help = document.createElement('span');
          help.className = 'control-help';
          help.textContent = helpTxt;
          labelWrap.appendChild(help);
        }
        row.appendChild(labelWrap);

        const enumOptions = configEnumOptionsForField(moduleName, key, doc);
        let inputEl = null;
        const valueWrap = document.createElement('div');
        valueWrap.className = 'control-value-wrap';

        if (doc && doc.widget === 'action' && doc.action) {
          valueWrap.appendChild(buildConfigAction(doc));
        } else if (doc && doc.widget === 'pool-driver') {
          const editor = buildPoolDriverEditor(value, moduleName, labelWrap.querySelector('.control-help'));
          inputEl = editor.input;
          inputEl.dataset.key = key; inputEl.dataset.kind = 'string'; inputEl.dataset.module = moduleName;
          storeConfigFieldInitialValue(inputEl, value);
          valueWrap.appendChild(editor.element);
        } else if (enumOptions && enumOptions.length > 0 && enumOptions.some((opt) => opt && typeof opt.color === 'string' && opt.color.trim().length > 0)) {
          const colorControl = createColorPickerControl(doc, key, value, enumOptions);
          inputEl = colorControl.input;
          inputEl.dataset.module = moduleName;
          valueWrap.classList.add('control-value-wrap-color');
          valueWrap.appendChild(colorControl.input);
          valueWrap.appendChild(colorControl.trigger);
        } else if (enumOptions && (enumOptions.length > 0 || isTftSensorRuntimeUiDoc(doc))) {
          const select = document.createElement('select');
          select.className = 'control-input';
          select.dataset.key = key;
          select.dataset.kind = configNumericKind(doc, value);
          if (doc && typeof doc.display_format === 'string') {
            select.dataset.format = doc.display_format;
          }
          const isBindingPortField = configIsBindingPortField(doc);
          const currentValue = isBindingPortField ? configNormalizeBindingPortSelectValue(value) : String(value);
          let hasSelectedOption = false;
          enumOptions.forEach((opt) => {
            if (!opt || typeof opt !== 'object') return;
            const optionEl = document.createElement('option');
            optionEl.value = String(opt.value);
            optionEl.textContent = (typeof opt.label === 'string' && opt.label.length > 0)
              ? opt.label
              : String(opt.value);
            if (typeof opt.color === 'string' && opt.color.trim().length > 0) {
              optionEl.dataset.color = opt.color.trim();
            }
            if (optionEl.value === currentValue) {
              optionEl.selected = true;
              hasSelectedOption = true;
            }
            select.appendChild(optionEl);
          });
          if (!hasSelectedOption && currentValue.length > 0) {
            const placeholder = document.createElement('option');
            placeholder.value = currentValue;
            placeholder.textContent = isBindingPortField
              ? ('Port inconnu (' + currentValue + ')')
              : isTftSensorRuntimeUiDoc(doc) ? tr('data.unavailable', 'Indisponible') : 'Valeur inconnue';
            if (isTftSensorRuntimeUiDoc(doc)) { placeholder.disabled = true; placeholder.hidden = true; }
            placeholder.selected = true;
            select.insertBefore(placeholder, select.firstChild);
          }
          storeConfigFieldInitialValue(select, isBindingPortField ? parseConfigNumericValue(currentValue, 'int', '') : value);
          inputEl = select;
          inputEl.dataset.module = moduleName;
          valueWrap.appendChild(select);
        } else if (doc && doc.widget === 'depends_on_mask') {
          const editor = buildDependencyMaskEditor(doc, key, value, moduleName);
          inputEl = editor.input;
          inputEl.dataset.module = moduleName;
          valueWrap.classList.add('control-value-wrap-mask');
          valueWrap.appendChild(editor.element);
        } else if (typeof value === 'boolean') {
          row.classList.add('control-row-bool');
          const switchView = buildFlowSwitch({
            checked: value,
            label: label.textContent || key
          });
          const sw = switchView.element;
          const input = switchView.input;
          input.dataset.key = key;
          input.dataset.kind = 'bool';
          storeConfigFieldInitialValue(input, value);
          inputEl = input;
          inputEl.dataset.module = moduleName;
          valueWrap.classList.add('control-value-wrap-bool');
          valueWrap.appendChild(sw);
        } else if (configNumericKind(doc, value) !== 'string') {
          const input = document.createElement('input');
          input.className = 'control-input';
          const displayFormat = (doc && typeof doc.display_format === 'string') ? doc.display_format : '';
          const numericKind = configNumericKind(doc, value);
          input.type = displayFormat === 'hex' ? 'text' : 'number';
          input.value = formatConfigValueForDisplay(
            configFieldNormalizedInitialValue(doc, value),
            displayFormat,
            doc
          );
          if (displayFormat !== 'hex') {
            const configuredStep = configNumericConstraint(doc, 'step');
            input.step = String(configuredStep !== null && configuredStep > 0
              ? configuredStep
              : (numericKind === 'float' ? 0.001 : 1));
            const configuredMinimum = configNumericConstraint(doc, 'minimum');
            const configuredMaximum = configNumericConstraint(doc, 'maximum');
            if (configuredMinimum !== null) input.min = String(configuredMinimum);
            if (configuredMaximum !== null) input.max = String(configuredMaximum);
          }
          input.dataset.key = key;
          input.dataset.kind = numericKind;
          input.dataset.label = label.textContent || key;
          if (displayFormat) {
            input.dataset.format = displayFormat;
          }
          storeConfigFieldInitialValue(input, configFieldNormalizedInitialValue(doc, value));
          inputEl = input;
          inputEl.dataset.module = moduleName;
          valueWrap.appendChild(input);
        } else {
          const isSecret = /pass|token|secret/i.test(key);
          const textValue = String(value ?? '');
          const input = document.createElement('input');
          input.className = 'control-input';
          input.type = isSecret ? 'password' : 'text';
          if (isSecret && textValue === '***') {
            input.value = '';
            input.placeholder = 'Conserver (masqué)';
            input.dataset.masked = '1';
          } else {
            input.value = textValue;
            input.dataset.masked = '0';
          }
          input.dataset.key = key;
          input.dataset.kind = 'string';
          input.dataset.label = label.textContent || key;
          storeConfigFieldInitialValue(input, value);
          inputEl = input;
          inputEl.dataset.module = moduleName;
          valueWrap.appendChild(input);
        }

        if (normalizeDigitalInputConfigKey(moduleName, key) === 'mode') {
          modeFieldInputEl = inputEl;
        }

        if (perFieldApply && inputEl) {
          const applyBtn = document.createElement('button');
          applyBtn.type = 'button';
          applyBtn.className = 'control-field-apply';
          applyBtn.innerHTML = fieldApplyCheckIcon;
          applyBtn.disabled = true;
          applyBtn.title = 'Aucun changement a appliquer';
          applyBtn.setAttribute('aria-label', applyBtn.title);
          applyBtn.addEventListener('click', async () => {
            if (onApplyField) {
              await onApplyField(inputEl, applyBtn);
            }
          });

          const syncApplyState = () => updateControlFieldApplyState(inputEl, applyBtn);
          inputEl.addEventListener('input', syncApplyState);
          inputEl.addEventListener('change', syncApplyState);
          updateControlFieldApplyState(inputEl, applyBtn);
          valueWrap.appendChild(applyBtn);
        } else if (controlsPrimaryPane && inputEl) {
          const syncPrimaryState = () => {
            validateConfigFieldValue(inputEl, { silent: true });
            updatePrimaryCfgApplyState();
          };
          inputEl.addEventListener('input', syncPrimaryState);
          inputEl.addEventListener('change', syncPrimaryState);
          validateConfigFieldValue(inputEl, { silent: true });
        }

        row.appendChild(valueWrap);
        containerEl.appendChild(row);
        row.dataset.configKey = key;
        visibilityEntries.push({ row, inputEl, key, doc });
        // Keep the manual counter value immediately below the reset action.
        // The same counter-only visibility rule hides both in "0 | État".
        if (key === 'counter_reset' && isDigitalInputConfigModule(moduleName)) {
          // A rate-only input has no cumulative counter to read or modify.
          const counterValueField = parseDigitalInputModeValue(data.mode) === 1
            ? buildCounterValueField(moduleName) : null;
          if (counterValueField) {
            counterValueField.row.dataset.configKey = 'counter_value';
            containerEl.appendChild(counterValueField.row);
            visibilityEntries.push({
              row: counterValueField.row,
              inputEl: counterValueField.input,
              key: 'counter_value',
              doc: { counter_only: true }
            });
          }
        }
      }

      if (isLocalTft) {
        const master = visibilityEntries.find(entry => entry.key === 'enabled');
        if (master && master.inputEl) {
          const refreshTftControls = () => {
            const enabled = readConfigFieldValue(master.inputEl) === true;
            visibilityEntries.forEach(entry => {
              if (entry === master) return;
              entry.row.style.opacity = enabled ? '' : '0.5';
              entry.row.querySelectorAll('input, select, button, textarea').forEach(control => {
                if (!enabled) {
                  if (!control.disabled) {
                    control.dataset.tftDisabled = '1';
                    control.disabled = true;
                  }
                } else if (control.dataset.tftDisabled === '1') {
                  control.disabled = false;
                  delete control.dataset.tftDisabled;
                }
              });
              if (entry.inputEl) {
                const applyBtn = entry.row.querySelector('.control-field-apply');
                if (applyBtn) updateControlFieldApplyState(entry.inputEl, applyBtn);
              }
            });
            if (controlsPrimaryPane && !perFieldApply) updatePrimaryCfgApplyState();
          };
          master.inputEl.addEventListener('change', refreshTftControls);
          refreshTftControls();
        }
      }

      // Declarative conditions also apply when the user changes a field before saving.
      const conditionalEntries = visibilityEntries.filter(entry => entry.doc && entry.doc.visible_when);
      if (conditionalEntries.length > 0) {
        const refreshVisibility = () => {
          conditionalEntries.forEach(entry => {
            const condition = entry.doc.visible_when;
            // `fields` shows the row when any listed field matches (e.g. primary or secondary port).
            const names = Array.isArray(condition.fields) ? condition.fields : [condition.field];
            const hidden = !names.some(name => {
              const source = visibilityEntries.find(item => item.key === name);
              const value = source ? readConfigFieldValue(source.inputEl) : data[name];
              return configConditionMatches(condition, value);
            });
            entry.row.hidden = hidden;
            if (entry.inputEl) {
              entry.inputEl.dataset.runtimeHidden = hidden ? '1' : '0';
              entry.inputEl.disabled = hidden;
            }
          });
          if (controlsPrimaryPane && !perFieldApply) updatePrimaryCfgApplyState();
        };
        visibilityEntries.forEach(entry => {
          if (entry.inputEl) entry.inputEl.addEventListener('change', refreshVisibility);
        });
        refreshVisibility();
      }

      if (isDigitalInputConfigModule(moduleName) && visibilityEntries.length > 0) {
        const readModeValue = () => {
          if (modeFieldInputEl) {
            const parsedInputMode = parseDigitalInputModeValue(readConfigFieldValue(modeFieldInputEl));
            if (Number.isFinite(parsedInputMode)) return parsedInputMode;
            if (modeFieldInputEl.tagName === 'SELECT' && modeFieldInputEl.selectedIndex >= 0) {
              const selectedOption = modeFieldInputEl.options[modeFieldInputEl.selectedIndex];
              const parsedLabelMode = parseDigitalInputModeValue(selectedOption ? selectedOption.textContent : '');
              if (Number.isFinite(parsedLabelMode)) return parsedLabelMode;
            }
          }
          const directMode = parseDigitalInputModeValue(data.mode);
          if (Number.isFinite(directMode)) return directMode;
          const modeCandidateKey = Object.keys(data).find((candidateKey) =>
            normalizeDigitalInputConfigKey(moduleName, candidateKey) === 'mode'
          );
          if (modeCandidateKey) {
            return parseDigitalInputModeValue(data[modeCandidateKey]);
          }
          return NaN;
        };
        const applyConditionalVisibility = () => {
          const modeValue = readModeValue();
          visibilityEntries.forEach((entry) => {
            // Port-driven rows (MQTT externe) have their own declarative rule.
            if (entry.doc && entry.doc.visible_when && Array.isArray(entry.doc.visible_when.fields)) return;
            const clean = normalizeDigitalInputConfigKey(moduleName, entry.key);
            const isCountControl = clean === 'counter_reset' ||
              clean === 'counter_value' || clean === 'counter_total' ||
              (entry.doc && entry.doc.mode1_only === true);
            const isFlowUnit = clean === 'flow_unit';
            const shouldHide = (modeValue === 0 &&
              isCounterModeOnlyConfigField(moduleName, entry.key, entry.doc)) ||
              (modeValue === 2 && isCountControl) ||
              (modeValue !== 2 && isFlowUnit);
            entry.row.hidden = shouldHide;
            if (entry.inputEl) {
              entry.inputEl.dataset.runtimeHidden = shouldHide ? '1' : '0';
              entry.inputEl.disabled = !!shouldHide;
            }
          });
          if (controlsPrimaryPane && !perFieldApply) {
            updatePrimaryCfgApplyState();
          }
        };
        applyConditionalVisibility();
        if (modeFieldInputEl) {
          modeFieldInputEl.addEventListener('input', applyConditionalVisibility);
          modeFieldInputEl.addEventListener('change', applyConditionalVisibility);
        }
      }

      if (controlsPrimaryPane && !perFieldApply) {
        updatePrimaryCfgApplyState();
      }
    }

    function renderFlowCfgFields(dataObj) {
      renderConfigFields(flowCfgFields, flowCfgCurrentModule, dataObj, {
        controlsPrimaryPane: true,
        perFieldApply: flowCfgApplyPerFieldEnabled(flowCfgCurrentModule),
        onApplyField: appliquerFlowCfgField
      });
    }

    // Runtime action, separate from ConfigStore's persisted configuration values.
    // In one-shot mode the catalogue is deliberately released: a confirmed
    // reboot is then required to rebuild and republish every HA entity.
    function buildHaDiscoveryRefreshField(config) {
      const row = document.createElement('div');
      row.className = 'control-row ha-discovery-refresh-row';
      const labelWrap = document.createElement('div');
      labelWrap.className = 'control-label-wrap';
      const title = document.createElement('span');
      title.className = 'control-label';
      title.textContent = cfgDocTr('cfgdocs.ha.refresh.label',
        'Rafraîchir la découverte Home Assistant');
      const help = document.createElement('span');
      help.className = 'control-help';
      help.textContent = cfgDocTr('cfgdocs.ha.refresh.help',
        'Republie les entités MQTT Discovery. Après la libération du catalogue, un redémarrage est nécessaire.');
      labelWrap.appendChild(title);
      labelWrap.appendChild(help);
      row.appendChild(labelWrap);

      const wrap = document.createElement('div');
      wrap.className = 'control-value-wrap ha-discovery-refresh-controls';
      const button = document.createElement('button');
      button.type = 'button';
      button.className = 'secondary ha-discovery-refresh';
      button.textContent = cfgDocTr('cfgdocs.ha.refresh.button', 'Rafraîchir les entités HA');
      const status = document.createElement('span');
      status.className = 'control-help ha-discovery-refresh-status';
      status.setAttribute('role', 'status');
      const enabled = config && config.enabled !== false;
      if (!enabled) {
        button.disabled = true;
        status.textContent = cfgDocTr('cfgdocs.ha.refresh.disabled',
          'Activez Home Assistant avant de lancer la découverte.');
      }
      button.addEventListener('click', async () => {
        if (button.disabled || flowCfgLocalApplyBusyDepth > 0) return;
        if (!window.confirm(cfgDocTr('cfgdocs.ha.refresh.confirm',
            'Republier toutes les entités Home Assistant ?'))) return;
        button.disabled = true;
        status.textContent = cfgDocTr('cfgdocs.ha.refresh.pending', 'Demande de découverte en cours…');
        try {
          // Do not retry this POST automatically: one refresh is one action.
          const response = await fetch('/api/ha/discovery/refresh',
            { method: 'POST', cache: 'no-store' });
          const result = await response.json().catch(() => null);
          if (response.status === 409 && result && result.restart_required) {
            status.textContent = cfgDocTr('cfgdocs.ha.refresh.requiresReboot',
              'Le catalogue a été libéré. Un redémarrage est nécessaire.');
            if (!window.confirm(cfgDocTr('cfgdocs.ha.refresh.rebootConfirm',
                'Redémarrer Flow.io pour reconstruire et republier toutes les entités HA ? Les changements non enregistrés seront perdus.'))) return;
            const reboot = await fetch('/api/system/reboot',
              { method: 'POST', cache: 'no-store' });
            const rebootResult = await reboot.json().catch(() => null);
            if (!reboot.ok || !rebootResult || rebootResult.ok !== true) {
              throw new Error('Reboot rejected');
            }
            status.textContent = cfgDocTr('cfgdocs.ha.refresh.restarting',
              'Redémarrage demandé. La découverte sera relancée au démarrage.');
            return;
          }
          if (!response.ok || !result || result.ok !== true) throw new Error('Refresh rejected');
          status.textContent = cfgDocTr('cfgdocs.ha.refresh.accepted',
            'Découverte relancée. Les publications se poursuivent en arrière-plan.');
        } catch (_) {
          status.textContent = cfgDocTr('cfgdocs.ha.refresh.failed',
            'Demande non confirmée. Vérifiez la connexion MQTT et les logs.');
        } finally {
          if (row.isConnected && enabled && flowCfgLocalApplyBusyDepth === 0) button.disabled = false;
        }
      });
      wrap.appendChild(button);
      row.appendChild(wrap);
      // Keep the response on a full-width line below the action button;
      // the previous inline-flex layout squeezed it to a vertical column.
      row.appendChild(status);
      return row;
    }

    function renderFlowCfgFieldsWithExtensions(dataObj) {
      renderFlowCfgFields(dataObj);
      if (flowCfgCurrentModule === 'ha') {
        flowCfgFields.appendChild(buildHaDiscoveryRefreshField(dataObj));
      }
      if (flowCfgCurrentPdmExtension &&
          flowCfgCurrentPdmExtension.data &&
          Object.keys(flowCfgCurrentPdmExtension.data).length > 0) {
        renderConfigFields(flowCfgFields, flowCfgCurrentPdmExtension.module, flowCfgCurrentPdmExtension.data, {
          append: true,
          sectionTitle: flowCfgPdmSectionTitle(flowCfgCurrentModule, dataObj),
          controlsPrimaryPane: true,
          perFieldApply: flowCfgApplyPerFieldEnabled(flowCfgCurrentModule),
          onApplyField: appliquerFlowCfgField
        });
      }
      const slot = flowCfgIoOutputSlotIndex(flowCfgCurrentModule, dataObj);
      if (slot >= 0) arrangeOutputFields(flowCfgFields, slot, flowCfgPoolSections);
      else {
        arrangeInputFields(flowCfgFields, flowCfgCurrentModule);
        if (flowCfgPoolSections.length) insertPoolSections(flowCfgFields, flowCfgPoolSections);
      }
      if (flowCfgCurrentModule === 'poollogic/robot') arrangeRobotDays(flowCfgFields);
      updatePrimaryCfgApplyState();
    }

    function arrangeRobotDays(container) {
      const days = Array.from({length: 7}, (_, i) =>
        container.querySelector('[data-key="robot_day_' + (i + 1) + '"]')?.closest('.control-row'));
      if (days.some(day => !day)) return;
      const group = document.createElement('fieldset');
      group.className = 'output-group robot-schedule';
      const legend = document.createElement('legend');
      legend.textContent = tr('robot.days', 'Jours de nettoyage du robot');
      const grid = document.createElement('div');
      grid.className = 'robot-week';
      const help = days[0].querySelector('.control-help');
      days[0].before(group);
      group.append(legend, grid);
      for (const day of days) {
        const label = day.querySelector('.control-label');
        const input = day.querySelector('input');
        if (label && input) {
          input.setAttribute('aria-label', label.textContent);
          label.textContent = label.textContent.slice(0, 3);
        }
        day.querySelector('.control-help')?.remove();
        grid.append(day);
      }
      if (help) group.append(help);
    }

    function configGroup(title) {
      const group = document.createElement('fieldset');
      group.className = 'output-group';
      const legend = document.createElement('legend');
      legend.textContent = title;
      group.appendChild(legend);
      return group;
    }

    function portConnected(input) {
      const port = Number(input?.value);
      return port > 0 && port < 65535;
    }

    function arrangeInputFields(container, moduleName) {
      const match = moduleName.match(/^io\/input\/(?:analog\/|digital\/)?([ai]\d{2})$/);
      if (!match) return;
      const id = match[1];
      const rows = new Map(Array.from(container.querySelectorAll('[data-config-key]'),
        row => [row.dataset.configKey, row]));
      const section = (title, keys) => {
        const group = configGroup(title);
        for (const key of keys) {
          if (rows.has(key)) group.append(rows.get(key));
          rows.delete(key);
        }
        if (group.children.length > 1) container.append(group);
        return group;
      };
      // MQTT settings follow the selected "MQTT externe" port (400), primary first.
      const mqttWrap = document.createElement('div');
      mqttWrap.className = 'mqtt-input-fields';
      const mqttKeys = id.startsWith('i')
        ? ['mqtt_topic','mqtt_key','mqtt_on','mqtt_off','mqtt_timeout_s']
        : ['mqtt_topic','mqtt_key','mqtt_timeout_s'];
      for (const key of mqttKeys) {
        if (rows.has(key)) mqttWrap.append(rows.get(key));
        rows.delete(key);
      }
      if (mqttWrap.children.length) container.append(mqttWrap);
      const portRows = {
        binding_port: rows.get('binding_port'),
        secondary_binding_port: rows.get('secondary_binding_port')
      };
      const placeMqtt = () => {
        if (!mqttWrap.children.length) return;
        const selected = ['binding_port','secondary_binding_port'].find(key =>
          Number(container.querySelector('[data-key="' + key + '"]')?.value) === 400);
        mqttWrap.hidden = !selected;
        if (selected && portRows[selected]) portRows[selected].after(mqttWrap);
      };
      const watchMqttPorts = () => {
        for (const key of ['binding_port','secondary_binding_port']) {
          const port = container.querySelector('[data-key="' + key + '"]');
          if (!port) continue;
          port.addEventListener('change', placeMqtt);
          port.addEventListener('input', placeMqtt);
        }
        placeMqtt();
      };
      const variables = tr('output.variables', 'Variables');
      if (id.startsWith('i')) {
        section(variables, [id + '_name']);
        section(tr('input.ports', 'Configuration des ports'),
          ['binding_port','secondary_binding_port',id + '_active_high',id + '_pull_mode']);
        section(tr('input.mode', 'Mode d’entrée'), ['mode','flow_unit', ...rows.keys()]);
        watchMqttPorts();
        return;
      }
      section(variables, [id + '_name',id + '_prec',id + '_unit']);
      const calibration = (title, binding, prefix) => {
        const group = section(title, [binding, prefix + 'c0', prefix + 'c1']);
        const port = group.querySelector('[data-key="' + binding + '"]');
        if (!port) return;
        const sync = () => {
          for (const key of [prefix + 'c0', prefix + 'c1']) {
            const field = group.querySelector('[data-key="' + key + '"]');
            if (!field) continue;
            field.disabled = !portConnected(port);
            field.dataset.runtimeHidden = field.disabled ? '1' : '0';
            updateControlFieldApplyState(field, field.closest('.control-row')?.querySelector('.control-field-apply'));
          }
          updatePrimaryCfgApplyState();
        };
        port.addEventListener('change', sync);
        port.addEventListener('input', sync);
        sync();
      };
      calibration(tr('output.primary','Port primaire'), 'binding_port', id + '_');
      calibration(tr('output.secondary','Port secondaire'), 'secondary_binding_port', 'secondary_');
      watchMqttPorts();
    }

    async function readPoolModule(module) {
      const body = await fetchConfigJson('/api/flowcfg/module?name=' + encodeURIComponent(module), module);
      if (!body.data || body.truncated) throw new Error(module);
      return body.data;
    }

    function isPoolSensorReference(key) {
      return key.endsWith('_io_id');
    }

    // Naming rule of poollogic/sensors: "<sensor>_io_id" selects an input and every
    // other "<sensor>_..." key is an option of that sensor. New options need no change here.
    function poolSensorOptionKeys(keys, reference) {
      const prefix = key => key.slice(0, -'io_id'.length);
      const prefixes = keys.filter(isPoolSensorReference).map(prefix);
      return keys.filter(key => !isPoolSensorReference(key) &&
        prefixes.filter(item => key.startsWith(item)).sort((a, b) => b.length - a.length)[0] === prefix(reference));
    }

    async function loadPoolSensorSections(moduleName) {
      const match = moduleName.match(/^io\/input\/(?:analog\/|digital\/)?([ai])(\d{2})$/);
      if (!match) return [];
      const ioId = (match[1] === 'a' ? 192 : 64) + Number(match[2]);
      const module = 'poollogic/sensors';
      const sensors = await readPoolModule(module);
      const keys = Object.keys(sensors);
      return keys.filter(key => isPoolSensorReference(key) && Number(sensors[key]) === ioId)
        .map(key => ({module, key, titleModule:module,
          data:Object.fromEntries(poolSensorOptionKeys(keys, key).map(option => [option, sensors[option]]))}))
        .filter(section => Object.keys(section.data).length);
    }

    async function loadPoolSections(slot) {
      const devices = await readPoolModule('poollogic/devices');
      const sections = [];
      for (const [key, branch] of Object.entries({
        dis_pump_slot:'chlorine', fill_slot:'refill', filtr_slot:'filtration',
        heater_slot:'heater', ph_pump_slot:'ph', robot_slot:'robot', swg_slot:'swg'
      })) {
        if (poolLogicDeviceSlotRef(devices[key]) !== poolLogicDeviceSlotRef(slot)) continue;
        const module = 'poollogic/' + branch;
        const [data] = await Promise.all([readPoolModule(module), ensureCfgDocsForModule(module)]);
        sections.push({module, data, key, titleModule:'poollogic/devices'});
      }
      return sections;
    }

    function insertPoolSections(container, poolSections) {
      const group = configGroup('PoolLogic');
      group.dataset.poolSections = '1';
      for (const { module, data, key, titleModule } of poolSections) {
        renderConfigFields(group, module, data, {
          append:true, controlsPrimaryPane:true,
          sectionTitle:configDocFor(titleModule, key, [])?.label || cfgPathLabel(module),
          perFieldApply:flowCfgApplyPerFieldEnabled(flowCfgCurrentModule),
          onApplyField:appliquerFlowCfgField
        });
        if (module === 'poollogic/robot') arrangeRobotDays(group);
      }
      container.insertBefore(group, container.querySelector('[data-output-specific]'));
    }

    async function loadIoPoolSections(loading, titleModule, loadId) {
      try {
        const [sections] = await Promise.all([loading, ensureCfgDocsForModule(titleModule)]);
        if (loadId !== flowCfgLoadId || !sections.length) return;
        // Never rebuild the editor: its inputs may have changed during the read.
        insertPoolSections(flowCfgFields, sections);
        flowCfgPoolSections = sections;
        updatePrimaryCfgApplyState();
      } catch (error) {
        if (loadId === flowCfgLoadId)
          flowCfgStatus.textContent = tr('output.poolFailed','Paramètres PoolLogic indisponibles.');
      }
    }

    function arrangeOutputFields(container, slot, poolSections = []) {
      const id = 'd' + String(slot).padStart(2, '0');
      const field = key => container.querySelector('[data-key="' + key + '"]');
      const row = key => field(key)?.closest('.control-row');
      const driver = container.querySelector('.pool-driver-editor');
      const section = (title, keys) => {
        const group = configGroup(title);
        for (const key of keys) if (row(key)) group.appendChild(row(key));
        if (group.children.length > 1) container.appendChild(group);
        return group;
      };
      container.querySelectorAll('.control-section-title,.control-divider').forEach(el => el.remove());
      section(tr('output.variables','Variables'), [id + '_name','enabled','depends_on_mask','max_uptime_day_s']);
      const retain = field('retain_on_warm_reboot');
      const initial = id + '_initial_on';
      section(tr('output.boot', 'Comportement au démarrage'), ['retain_on_warm_reboot', initial]);
      const relabel = (key, text) => {
        const label = row(key)?.querySelector('.control-label');
        if (label) label.textContent = text;
      };
      relabel('enabled', tr('output.enabled', 'Équipement activé'));
      relabel('binding_port', tr('output.primary', 'Port primaire'));
      relabel('secondary_binding_port', tr('output.secondary', 'Port secondaire'));
      relabel('depends_on_mask', tr('output.mask', 'Masque de dépendance'));
      relabel('retain_on_warm_reboot', tr('output.retain','Restaurer le dernier état mémorisé'));
      const command = section(tr('output.command','Commande équipement'), ['driver']);
      const physical = section(tr('output.physical','Configuration des sorties physiques'),
        ['binding_port','secondary_binding_port',id + '_active_high',id + '_momentary',id + '_pulse_ms']);
      command.appendChild(physical);
      if (driver?.settings) {
        const details = configGroup('');
        const legend = details.querySelector('legend');
        details.append(driver.settings);
        const layout = () => {
          physical.hidden = driver.dataset.physical !== 'true';
          legend.textContent = driver.dataset.modeTitle;
          if (driver.dataset.mode === '0' && !driver.settings.children.length) details.remove();
          else physical.after(details);
        };
        driver.addEventListener('driver-layout', layout);
        layout();
      }
      section(tr('output.specific','Paramètres spécifiques'),
        ['flow_l_h','requested_rpm','tank_cap_ml','tank_init_ml']).dataset.outputSpecific = '1';
      if (poolSections.length) insertPoolSections(container, poolSections);
      const mask = field('depends_on_mask');
      if (mask && driver?.dependencyControls) {
        const rules = document.createElement('div');
        rules.className = 'output-rules';
        row('depends_on_mask').appendChild(rules);
        const refresh = () => driver.dependencyControls(rules, Number(mask.value));
        mask.addEventListener('change', refresh);
        refresh();
      }
      const sync = () => {
        const primary = portConnected(field('binding_port'));
        const secondary = portConnected(field('secondary_binding_port'));
        const connected = primary && secondary;
        const pulse = field(id + '_momentary');
        if (pulse) pulse.disabled = !connected;
        const duration = field(id + '_pulse_ms');
        if (duration) duration.disabled = !connected || !pulse?.checked;
        if (driver) {
          driver.dataset.connected = String(primary || secondary);
          driver.dataset.pulse = String(Boolean(pulse?.checked));
          driver.validateSelection?.();
        }
        relabel(initial, retain?.checked ? tr('output.fallback','État de secours ON/OFF') :
          tr('output.preset','État prédéfini ON/OFF'));
      };
      for (const key of ['binding_port','secondary_binding_port',id + '_momentary','retain_on_warm_reboot']) {
        field(key)?.addEventListener('change', sync);
        field(key)?.addEventListener('input', sync);
      }
      sync();
    }

    function flowCfgIoOutputSlotIndex(moduleName, dataObj) {
      const cleanModule = nettoyerNomFlowCfg(moduleName).toLowerCase();
      const match = cleanModule.match(/^(?:io\/output\/)?d(\d{1,2})$/);
      if (match) {
        const slot = Number.parseInt(match[1], 10);
        if (Number.isFinite(slot) && slot >= 0 && slot < 24) return slot;
      }
      const data = (dataObj && typeof dataObj === 'object') ? dataObj : null;
      if (data) {
        const key = Object.keys(data).find((candidate) => /^d\d{2}_name$/i.test(String(candidate || '').trim()));
        if (key) {
          const keyMatch = String(key).match(/^d(\d{2})_name$/i);
          const slot = keyMatch ? Number.parseInt(keyMatch[1], 10) : -1;
          if (Number.isFinite(slot) && slot >= 0 && slot < 24) return slot;
        }
      }
      return -1;
    }

    function flowCfgPdmModuleForIoOutput(moduleName, dataObj) {
      const slot = flowCfgIoOutputSlotIndex(moduleName, dataObj);
      if (slot < 0) return '';
      return 'pdm/pd' + String(slot);
    }

    function flowCfgPdmSectionTitle(moduleName, dataObj) {
      const slot = flowCfgIoOutputSlotIndex(moduleName, dataObj);
      if (slot < 0) return 'Extension PoolDevice';
      const label = String(ioOutputPdmLabels[slot] || '').trim();
      if (!label) return 'Extension PoolDevice (pd' + String(slot) + ')';
      return 'Extension PoolDevice - ' + label + ' (pd' + String(slot) + ')';
    }

    async function ensureFlowCfgPoolDeviceOptions(forceReload) {
      if (flowCfgPoolDeviceOptionsPromise) return flowCfgPoolDeviceOptionsPromise;
      if (!forceReload && flowCfgPoolDeviceOptions &&
          Date.now() - flowCfgPoolDeviceOptionsTs < flowCfgPoolDeviceOptionsTtlMs) {
        return flowCfgPoolDeviceOptions;
      }
      const generation = cfgTreeNameGeneration;
      flowCfgPoolDeviceOptionsPromise = fetchConfigJson(
        '/api/runtime/pooldevice_options?config=1', 'options équipements indisponibles'
      ).then(payload => {
        if (generation !== cfgTreeNameGeneration) return flowCfgPoolDeviceOptions;
        if (!Array.isArray(payload.options) || !Array.isArray(payload.outputs)) throw new Error('options');
        flowCfgOutputOptions = payload.outputs;
        flowCfgPoolDeviceOptions = payload.options;
        flowCfgPoolDeviceOptionsTs = Date.now();
        for (const option of payload.options) {
          const path = poolLogicDeviceIoOutputModule(option.value);
          if (!path) continue;
          const name = String(option.outputName ?? option.name ?? '').trim();
          poolLogicDeviceIoOutputNames[option.value] = name;
          cfgTreeNodeTextNames[path] = name;
          updateCfgTreeVisibleNodeLabel(path);
        }
        return flowCfgPoolDeviceOptions;
      }).catch(() => null).finally(() => {
        if (generation === cfgTreeNameGeneration) flowCfgPoolDeviceOptionsPromise = null;
      });
      return flowCfgPoolDeviceOptionsPromise;
    }

    async function loadFlowCfgPdmExtensionData(moduleName, dataObj) {
      // The configuration tree groups dNN with pdNN, independently of the
      // driver's physical outputs (RS485 has none; discrete drivers have several).
      const pdmModule = flowCfgPdmModuleForIoOutput(moduleName, dataObj);
      if (!pdmModule) return null;
      const data = await fetchConfigJson('/api/flowcfg/module?name=' + encodeURIComponent(pdmModule), pdmModule);
      if (!data.data || typeof data.data !== 'object' || data.truncated) throw new Error(pdmModule);
      return {module: pdmModule, data: data.data};
    }

    function buildPatchJsonFromFields(fieldsContainer, moduleName) {
      if (!moduleName) throw new Error('branche non sélectionnée');
      const patch = {};
      const fields = fieldsContainer.querySelectorAll('[data-key]');
      fields.forEach((el) => {
        if (el.dataset.runtimeHidden === '1' || el.dataset.tftDisabled === '1') return;
        // Never overwrite an untouched setting from an embedded branch.
        if (el.dataset.module?.startsWith('poollogic/') && /^io\/(?:input|output)\//.test(moduleName) &&
            !configFieldIsDirty(el)) return;
        const targetModule = nettoyerNomFlowCfg(el.dataset.module || moduleName);
        if (!targetModule) return;
        const key = el.dataset.key;
        const kind = el.dataset.kind;
        if (!key || !kind) return;
        if (!patch[targetModule]) patch[targetModule] = {};
        const modulePatch = patch[targetModule];
        if (kind === 'bool') {
          modulePatch[key] = readConfigFieldValueStrict(el);
          return;
        }
        if (kind === 'int') {
          modulePatch[key] = readConfigFieldValueStrict(el);
          return;
        }
        if (kind === 'float') {
          modulePatch[key] = readConfigFieldValueStrict(el);
          return;
        }
        const masked = el.dataset.masked === '1';
        const raw = String(el.value ?? '');
        if (masked && raw.length === 0) return;
        modulePatch[key] = raw;
      });
      return JSON.stringify(patch);
    }

    function buildFlowCfgPatchJson() {
      return buildPatchJsonFromFields(flowCfgFields, flowCfgCurrentModule);
    }

    async function chargerFlowCfgModule(moduleName) {
      const loadId = ++flowCfgLoadId;
      beginFlowCfgLoading('Chargement de la branche...', { tree: false, detail: true });
      const m = nettoyerNomFlowCfg(moduleName);
      try {
        if (!m) {
          resetFlowCfgEditor('Aucune branche sélectionnée.');
          return;
        }
        const [data] = await Promise.all([
          fetchConfigJson('/api/flowcfg/module?name=' + encodeURIComponent(m), 'lecture ' + m),
          ensureCfgDocsForModule(m)
        ]);
        if (loadId !== flowCfgLoadId) return;
        if (!data.data || typeof data.data !== 'object') throw new Error('lecture ' + m);
        if (/^network\/modbus-tcp\/(?:502|503|504)$/.test(m.toLowerCase())) {
          await ensureModbusDeviceOptions();
        }
        if (m.startsWith('tft/s3/sensors/slot')) {
          await loadTftSensorDataValueInfo(m);
        }
        const pdmModule = flowCfgPdmModuleForIoOutput(m, data.data);
        let extension = null;
        let optionsMissing = false;
        if (pdmModule || dependencyMaskSlotFromModule(m) >= 0) {
          const [device, options] = await Promise.all([
            loadFlowCfgPdmExtensionData(m, data.data), ensureFlowCfgPoolDeviceOptions(),
            pdmModule ? ensureCfgDocsForModule(pdmModule) : null
          ]);
          optionsMissing = !options;
          extension = device;
        }
        if (isWaveshareProfile() && m === 'poollogic/devices') {
          await loadPoolLogicDeviceSlotLabels(true);
        }
        if (m === 'hmi/nextion' || m === 'tft/s3') {
          await loadNextionMotionInputNames();
        }
        if (loadId !== flowCfgLoadId) return;
        flowCfgCurrentModule = m;
        flowCfgCurrentData = data.data;
        flowCfgCurrentPdmExtension = extension;
        flowCfgPoolSections = [];
        renderFlowCfgFieldsWithExtensions(flowCfgCurrentData);
        if (pdmModule && isWaveshareProfile())
          void loadIoPoolSections(loadPoolSections(flowCfgIoOutputSlotIndex(m, data.data)), 'poollogic/devices', loadId);
        else if (m.startsWith('io/input/') && isWaveshareProfile())
          void loadIoPoolSections(loadPoolSensorSections(m), 'poollogic/sensors', loadId);
        flowCfgStatus.textContent = optionsMissing
          ? tr('output.optionsMissing', 'Options équipement indisponibles. Actualisez pour réessayer.')
          : data.truncated
          ? tr('config.branchLoadedTruncated', 'Branche chargée (tronquée, capacité du buffer atteinte).')
          : tr('config.branchLoaded', 'Branche chargée.');
      } catch (err) {
        if (loadId !== flowCfgLoadId) return;
        flowCfgCurrentPdmExtension = null;
        resetFlowCfgEditor('Chargement branche échoué: ' + err);
      } finally {
        endFlowCfgLoading({ tree: false, detail: true });
      }
    }

    function markCfgUnavailable() {
      const emptyRootNode = {
        prefix: '',
        hasExact: false,
        children: []
      };
      flowCfgChildrenCache = { [cfgCacheKey('')]: emptyRootNode };
      flowCfgExpandedNodes = new Set();
      flowCfgPath = [];
      flowCfgCurrentModule = '';
      flowCfgCurrentData = {};
    }

    function formatCfgLoadStatus(finalMessage) {
      return finalMessage
        ? 'ConfigStore indisponible pour le moment. Nouvelle tentative automatique...'
        : 'ConfigStore se prépare... nouvelle tentative.';
    }

    async function chargerFlowCfgModules(forceReload) {
      const force = !!forceReload;
      if (force) {
        flowCfgChildrenCache = {};
        flowCfgExpandedNodes = new Set();
      }
      try {
        await ensureCfgPathLoaded('', force);
        await selectFlowCfgPath(currentCfgTreePath(), force);
        return { ok: true };
      } catch (err) {
        markCfgUnavailable();
        renderFlowCfgCurrentPath('', null);
        renderFlowCfgTree();
        resetPrimaryCfgEditor('Aucune branche disponible.');
        return { ok: false };
      }
    }

    async function ensureFlowCfgLoaded(forceReload) {
      const force = !!forceReload;
      if (force) {
        flowCfgFailureStreak = 0;
      }
      if (flowCfgLoadPromise) {
        await flowCfgLoadPromise;
        if (!force) {
          return;
        }
      }

      flowCfgLoadPromise = (async () => {
        if (!flowCfgDocsLoaded) {
          await chargerFlowCfgDocs();
        }

        const wasLoaded = flowCfgLoadedOnce;
        const retryDelaysMs = (wasLoaded && !force) ? [0] : [0, 900, 2200, 3600];
        let loadResult = { ok: false };
        for (let attempt = 0; attempt < retryDelaysMs.length; ++attempt) {
          if (retryDelaysMs[attempt] > 0) {
            await waitMs(retryDelaysMs[attempt]);
          }
          loadResult = await chargerFlowCfgModules(force || attempt > 0);
          if (loadResult.ok) {
            flowCfgLoadedOnce = true;
            flowCfgFailureStreak = 0;
            stopFlowCfgRetry();
            return;
          }
          if (attempt + 1 < retryDelaysMs.length) {
            flowCfgStatus.textContent = formatCfgLoadStatus(false);
          }
        }

        if (isPageActive('page-control')) {
          flowCfgFailureStreak += 1;
          const retryDelayMs = Math.min(60000, 2500 + ((flowCfgFailureStreak - 1) * 2500));
          flowCfgStatus.textContent = formatCfgLoadStatus(true);
          scheduleFlowCfgRetry(retryDelayMs);
        }
      })();

      try {
        await flowCfgLoadPromise;
      } finally {
        flowCfgLoadPromise = null;
      }
    }

    function formatFlowCfgApplyError(data) {
      const err = (data && typeof data === 'object' && data.err && typeof data.err === 'object') ? data.err : {};
      const code = typeof err.code === 'string' ? err.code : '';
      const where = typeof err.where === 'string' ? err.where : '';

      if (code === 'ArgsTooLarge' || code === 'CfgTruncated') {
        return 'Trop de changements en une seule fois (' + (where || 'flowcfg') + ').';
      }
      if (code === 'NotReady') {
        return 'ConfigStore temporairement indisponible (' + (where || 'flowcfg') + ').';
      }
      if (code === 'IoError') {
        return 'Erreur d’accès au ConfigStore (' + (where || 'flowcfg') + ').';
      }
      if (code === 'BadCfgJson') {
        return 'Patch de configuration invalide (' + (where || 'flowcfg') + ').';
      }
      if (code === 'CfgApplyFailed') {
        return 'flow.io a refusé la configuration (' + (where || 'flowcfg') + ').';
      }
      if (code) {
        return code + (where ? ' (' + where + ')' : '');
      }
      return 'apply refusé';
    }

    // Same-origin Web tabs share invalidations only. Reload from ConfigStore,
    // never copy values between controls or replace unsaved drafts.
    const poolCfgChannel = typeof BroadcastChannel === 'function'
      ? new BroadcastChannel('flowio-pool-config') : null;
    if (poolCfgChannel) poolCfgChannel.onmessage = ({ data }) => {
      if (!Array.isArray(data) || !flowCfgCurrentModule || !isPageActive('page-control')) return;
      const interested = data.includes(flowCfgCurrentModule) ||
        (flowCfgCurrentModule.startsWith('io/output/') &&
          (data.includes('poollogic/devices') || flowCfgPoolSections.some(s => data.includes(s.module)))) ||
        (flowCfgCurrentModule.startsWith('io/input/') && data.includes('poollogic/sensors'));
      if (!interested || flowCfgLocalApplyBusyDepth > 0) return;
      if (Array.from(flowCfgFields.querySelectorAll('[data-key]')).some(configFieldIsDirty)) {
        flowCfgStatus.textContent = tr('output.poolChanged','PoolLogic a changé. Vérifiez vos modifications avant de sauvegarder.');
        return;
      }
      chargerFlowCfgModule(flowCfgCurrentModule);
    };

    function notifyPoolConfig(patch) {
      const paths = Object.keys(JSON.parse(patch)).filter(path => path.startsWith('poollogic/'));
      if (paths.length) poolCfgChannel?.postMessage(paths);
    }

    async function appliquerFlowCfgField(inputEl, applyBtn) {
      if (!inputEl || !applyBtn || !flowCfgCurrentModule) return;
      const key = String(inputEl.dataset.key || '').trim();
      if (!key) return;
      if (!configFieldIsDirty(inputEl)) {
        updateControlFieldApplyState(inputEl, applyBtn);
        return;
      }

      try {
        applyBtn.disabled = true;
        applyBtn.classList.add('is-pending');
        flowCfgStatus.textContent = 'Application du champ "' + key + '"...';

        const patch = buildFlowCfgSingleFieldPatchJson(flowCfgCurrentModule, inputEl);
        const body = new URLSearchParams();
        body.set('patch', patch);
        const res = await fetchWithBusyRetry('/api/flowcfg/apply', {
          method: 'POST',
          headers: { 'Content-Type': 'application/x-www-form-urlencoded;charset=UTF-8' },
          body: body.toString()
        });
        const data = await res.json().catch(() => ({}));
        if (!res.ok || !data || data.ok !== true) {
          throw new Error(formatFlowCfgApplyError(data));
        }

        notifyPoolConfig(patch);
        clearCfgTreeNodeTextNameCache();
        await chargerFlowCfgModule(flowCfgCurrentModule);
        renderFlowCfgTree();
        await refreshWebUiLocale(true);
        flowCfgStatus.textContent = 'Champ "' + key + '" applique.';
      } catch (err) {
        flowCfgStatus.textContent = 'Application du champ echouee: ' + err;
        updateControlFieldApplyState(inputEl, applyBtn);
      }
    }

    async function appliquerPrimaryCfg() {
      setFlowCfgLocalApplyBusy(true, tr('cfg.apply.busy', 'Application de la configuration en cours...'));
      try {
        const patch = buildFlowCfgPatchJson();
        const body = new URLSearchParams();
        body.set('patch', patch);
        const res = await fetchWithBusyRetry('/api/flowcfg/apply', {
          method: 'POST',
          headers: { 'Content-Type': 'application/x-www-form-urlencoded;charset=UTF-8' },
          body: body.toString()
        });
        const data = await res.json().catch(() => ({}));
        if (!res.ok || !data || data.ok !== true) {
          throw new Error(formatFlowCfgApplyError(data));
        }
        flowCfgStatus.textContent = 'Configuration appliquée.';
        notifyPoolConfig(patch);
        clearCfgTreeNodeTextNameCache();
        await chargerFlowCfgModule(flowCfgCurrentModule);
        renderFlowCfgTree();
        await refreshWebUiLocale(true);
      } catch (err) {
        flowCfgStatus.textContent = 'Application cfg échouée: ' + err;
      } finally {
        setFlowCfgLocalApplyBusy(false);
      }
    }

    function setFlowCfgBackupStatus(message, tone, omittedSecrets = []) {
      if (!flowCfgBackupStatus) return;
      // Dynamic backup reports must not be overwritten by periodic i18n refresh.
      flowCfgBackupStatus.removeAttribute('data-i18n');
      flowCfgBackupStatus.textContent = String(message || '').trim() || 'Sauvegarde configuration prête.';
      if (omittedSecrets.length) {
        const heading = document.createElement('p');
        heading.style.fontWeight = 'bold';
        heading.textContent = 'Informations à compléter — secrets non restaurés';
        const explanation = document.createElement('p');
        explanation.textContent = 'Les valeurs déjà configurées sont conservées. Les secrets manquants doivent être renseignés manuellement.';
        const list = document.createElement('ul');
        omittedSecrets.forEach((field) => {
          const item = document.createElement('li');
          item.textContent = field;
          list.appendChild(item);
        });
        flowCfgBackupStatus.append(heading, explanation, list);
      }
      flowCfgBackupStatus.classList.remove('is-ok', 'is-error', 'is-busy');
      if (tone === 'ok') flowCfgBackupStatus.classList.add('is-ok');
      if (tone === 'error') flowCfgBackupStatus.classList.add('is-error');
      if (tone === 'busy') flowCfgBackupStatus.classList.add('is-busy');
    }

    function setFlowCfgBackupProgress(percent, visible, label) {
      const show = !!visible;
      if (flowCfgBackupProgress) flowCfgBackupProgress.hidden = !show;
      if (flowCfgBackupProgressLabel && typeof label === 'string' && label.trim().length > 0) {
        flowCfgBackupProgressLabel.textContent = label.trim();
      }

      if (!show) {
        if (flowCfgBackupPct) flowCfgBackupPct.textContent = '0%';
        if (flowCfgBackupProgressBar) {
          flowCfgBackupProgressBar.style.width = '0%';
          flowCfgBackupProgressBar.classList.remove('is-complete');
        }
        if (flowCfgBackupProgressDot) flowCfgBackupProgressDot.hidden = false;
        return;
      }

      const safePercent = Math.max(0, Math.min(100, Math.round(Number(percent) || 0)));
      if (flowCfgBackupPct) flowCfgBackupPct.textContent = safePercent + '%';
      if (flowCfgBackupProgressBar) {
        flowCfgBackupProgressBar.style.width = safePercent + '%';
        flowCfgBackupProgressBar.classList.toggle('is-complete', safePercent >= 100);
      }
      if (flowCfgBackupProgressDot) flowCfgBackupProgressDot.hidden = safePercent >= 100;
    }

    function setFlowCfgBackupBusy(busy) {
      flowCfgBackupBusy = !!busy;
      if (flowCfgExportBtn) flowCfgExportBtn.disabled = flowCfgBackupBusy;
      if (flowCfgImportBtn) flowCfgImportBtn.disabled = flowCfgBackupBusy;
      if (flowCfgImportFileInput) flowCfgImportFileInput.disabled = flowCfgBackupBusy;
    }

    function flowCfgBackupIsoDateForFile(dateLike) {
      const d = dateLike instanceof Date ? dateLike : new Date();
      const pad = (value) => String(value).padStart(2, '0');
      return d.getUTCFullYear()
        + pad(d.getUTCMonth() + 1)
        + pad(d.getUTCDate())
        + '-'
        + pad(d.getUTCHours())
        + pad(d.getUTCMinutes())
        + pad(d.getUTCSeconds());
    }

    function flowCfgBackupDownloadText(filename, textContent) {
      const blob = new Blob([textContent], { type: 'application/json;charset=utf-8' });
      const url = URL.createObjectURL(blob);
      const anchor = document.createElement('a');
      anchor.href = url;
      anchor.download = filename;
      anchor.rel = 'noopener';
      document.body.appendChild(anchor);
      anchor.click();
      setTimeout(() => {
        document.body.removeChild(anchor);
        URL.revokeObjectURL(url);
      }, 0);
    }

    function flowCfgBackupShouldRedactField(key, value) {
      const normalizedKey = String(key || '').trim().toLowerCase();
      if (!normalizedKey) return false;
      if (/pass|token|secret|api[_-]?key/.test(normalizedKey)) return true;
      if (typeof value === 'string' && value.trim() === '***') return true;
      return false;
    }

    function flowCfgBackupRedactModuleData(moduleName, moduleData) {
      const result = {};
      const redactedFields = [];
      const source = (moduleData && typeof moduleData === 'object' && !Array.isArray(moduleData)) ? moduleData : {};
      Object.keys(source).sort().forEach((key) => {
        const value = source[key];
        if (flowCfgBackupShouldRedactField(key, value)) {
          result[key] = flowCfgBackupRedactedToken;
          redactedFields.push({
            module: moduleName,
            key: key,
            reason: 'secret'
          });
          return;
        }
        result[key] = value;
      });
      return { data: result, redactedFields };
    }

    async function flowCfgBackupFetchModules() {
      const normalizeModules = (data) => {
        if (!Array.isArray(data && data.modules)) {
          throw new Error('liste modules ConfigStore invalide');
        }
        return data.modules
          .filter((moduleName) => typeof moduleName === 'string' && moduleName.trim().length > 0)
          .map((moduleName) => moduleName.trim())
          .sort((left, right) => left.localeCompare(right));
      };
      const data = await fetchOkJson(
        '/api/flowcfg/modules',
        { cache: 'no-store' },
        'liste modules ConfigStore indisponible',
        fetchWithBusyRetry
      );
      return normalizeModules(data);
    }

    async function flowCfgBackupFetchModule(moduleName) {
      const data = await fetchOkJson(
        '/api/flowcfg/module?name=' + encodeURIComponent(moduleName),
        { cache: 'no-store' },
        'lecture module ' + moduleName + ' impossible',
        fetchWithBusyRetry
      );
      if (!data || typeof data.data !== 'object' || Array.isArray(data.data)) {
        throw new Error('module ' + moduleName + ' invalide');
      }
      return {
        data: data.data,
        truncated: !!data.truncated
      };
    }

    function flowCfgBackupValidatePrimitiveValue(value, moduleName, key) {
      if (typeof value === 'string' || typeof value === 'number' || typeof value === 'boolean') return;
      throw new Error('Valeur invalide pour ' + moduleName + '.' + key + ' (type non supporté).');
    }

    function flowCfgBackupNormalizeStoreSection(rawStore) {
      const store = rawStore && typeof rawStore === 'object' ? rawStore : {};
      const rawModules = (store.modules && typeof store.modules === 'object' && !Array.isArray(store.modules))
        ? store.modules
        : {};
      const modules = {};
      Object.keys(rawModules).forEach((moduleName) => {
        const cleanModuleName = String(moduleName || '').trim();
        if (!cleanModuleName) return;
        const rawModuleData = rawModules[moduleName];
        if (!rawModuleData || typeof rawModuleData !== 'object' || Array.isArray(rawModuleData)) {
          throw new Error('Module invalide dans backup: ' + cleanModuleName + '.');
        }
        const normalizedData = {};
        Object.keys(rawModuleData).forEach((key) => {
          const cleanKey = String(key || '').trim();
          if (!cleanKey) return;
          const value = rawModuleData[key];
          flowCfgBackupValidatePrimitiveValue(value, cleanModuleName, cleanKey);
          normalizedData[cleanKey] = value;
        });
        modules[cleanModuleName] = normalizedData;
      });

      const truncatedModules = Array.isArray(store.truncated_modules)
        ? store.truncated_modules
            .filter((moduleName) => typeof moduleName === 'string' && moduleName.trim().length > 0)
            .map((moduleName) => moduleName.trim())
        : [];

      const redactedFields = Array.isArray(store.redacted_fields)
        ? store.redacted_fields
            .filter((entry) => entry && typeof entry === 'object')
            .map((entry) => ({
              module: String(entry.module || '').trim(),
              key: String(entry.key || '').trim()
            }))
            .filter((entry) => entry.module.length > 0 && entry.key.length > 0)
        : [];

      const failedModules = Array.isArray(store.failed_modules)
        ? store.failed_modules
            .filter((entry) => entry && typeof entry === 'object')
            .map((entry) => ({
              module: String(entry.module || '').trim(),
              reason: String(entry.reason || '').trim()
            }))
            .filter((entry) => entry.module.length > 0)
        : [];

      return {
        modules,
        truncated_modules: truncatedModules,
        redacted_fields: redactedFields,
        failed_modules: failedModules
      };
    }

    function flowCfgBackupValidateDocument(parsedDoc) {
      if (!parsedDoc || typeof parsedDoc !== 'object') {
        throw new Error('Backup invalide (objet JSON attendu).');
      }
      if (String(parsedDoc.format || '').trim() !== flowCfgBackupFormat) {
        throw new Error('Backup invalide (format non reconnu).');
      }
      const version = Number(parsedDoc.version);
      if (version !== 1 && version !== flowCfgBackupVersion) {
        throw new Error('Backup invalide (version non supportée).');
      }
      let rawStore = null;
      if (version === flowCfgBackupVersion) {
        rawStore = (parsedDoc.store && typeof parsedDoc.store === 'object') ? parsedDoc.store : null;
      } else {
        const legacyStores = (parsedDoc.stores && typeof parsedDoc.stores === 'object') ? parsedDoc.stores : null;
        rawStore = legacyStores && legacyStores.flow && typeof legacyStores.flow === 'object'
          ? legacyStores.flow
          : null;
      }
      if (!rawStore) throw new Error('Backup invalide (ConfigStore absent).');
      return {
        format: flowCfgBackupFormat,
        version: flowCfgBackupVersion,
        store: flowCfgBackupNormalizeStoreSection(rawStore)
      };
    }

    function flowCfgBackupBuildRedactedFieldSet(redactedFields) {
      const set = new Set();
      (Array.isArray(redactedFields) ? redactedFields : []).forEach((entry) => {
        const moduleName = String(entry && entry.module ? entry.module : '').trim();
        const key = String(entry && entry.key ? entry.key : '').trim();
        if (!moduleName || !key) return;
        set.add(moduleName + '\u0000' + key);
      });
      return set;
    }

    function flowCfgBackupBuildModulePatch(moduleName, moduleData, redactedFieldSet) {
      const patch = {};
      const source = (moduleData && typeof moduleData === 'object' && !Array.isArray(moduleData)) ? moduleData : {};
      Object.keys(source).sort().forEach((key) => {
        const value = source[key];
        if (value === flowCfgBackupRedactedToken) return;
        if (redactedFieldSet && redactedFieldSet.has(moduleName + '\u0000' + key)) return;
        patch[key] = value;
      });
      return patch;
    }

    function flowCfgBackupSplitModulePatch(moduleName, modulePatch, maxBytes) {
      const keys = Object.keys(modulePatch || {}).sort();
      if (!keys.length) return [];

      const chunks = [];
      let current = {};
      keys.forEach((key) => {
        const next = Object.assign({}, current, { [key]: modulePatch[key] });
        const nextPatch = { [moduleName]: next };
        if (utf8ByteLength(JSON.stringify(nextPatch)) <= maxBytes) {
          current = next;
          return;
        }

        if (Object.keys(current).length > 0) {
          chunks.push({ [moduleName]: current });
        }
        current = { [key]: modulePatch[key] };
        const singlePatch = { [moduleName]: current };
        const singleBytes = utf8ByteLength(JSON.stringify(singlePatch));
        if (singleBytes > flowCfgBackupSinglePatchMaxBytes) {
          throw new Error('Champ trop volumineux pour import: ' + moduleName + '.' + key);
        }
        if (singleBytes > maxBytes) {
          chunks.push(singlePatch);
          current = {};
        }
      });

      if (Object.keys(current).length > 0) {
        chunks.push({ [moduleName]: current });
      }
      return chunks;
    }

    async function flowCfgBackupApplyPatch(patchJson) {
      const response = await fetchJsonResponse(
        '/api/flowcfg/apply',
        createFormPostOptions({ patch: patchJson }),
        fetchWithBusyRetry
      );
      if (!response.res.ok || !response.data || response.data.ok !== true) {
        throw new Error(formatFlowCfgApplyError(response.data));
      }
    }

    async function exportFlowCfgBackup() {
      if (flowCfgBackupBusy) return;
      setFlowCfgBackupBusy(true);
      const startedAt = Date.now();
      try {
        setFlowCfgBackupStatus('Préparation de l\'export ConfigStore...', 'busy');
        setFlowCfgBackupProgress(0, true, 'Export ConfigStore');
        const createdAt = new Date();
        const backupDoc = {
          format: flowCfgBackupFormat,
          version: flowCfgBackupVersion,
          created_at_utc: createdAt.toISOString(),
          meta: {
            firmware: localFirmwareVersion || '-',
            profile: webProfileName || ''
          },
          store: {
            modules: {},
            truncated_modules: [],
            redacted_fields: [],
            failed_modules: []
          }
        };

        setFlowCfgBackupStatus('Lecture des modules ' + cfgStoreLabel() + '...', 'busy');
        const modules = await flowCfgBackupFetchModules();
        const totalModuleCount = modules.length;
        backupDoc.store.module_count = totalModuleCount;

        let exportedModuleCount = 0;
        if (totalModuleCount === 0) {
          setFlowCfgBackupProgress(100, true, 'Export ConfigStore');
        }

        for (let i = 0; i < modules.length; i += 1) {
          const moduleName = modules[i];
          const moduleOrder = exportedModuleCount + 1;
          setFlowCfgBackupStatus(
            'Export ConfigStore : ' + moduleOrder + '/' + totalModuleCount + ' ' + moduleName + '...',
            'busy'
          );
          let modulePayload = null;
          try {
            modulePayload = await flowCfgBackupFetchModule(moduleName);
          } catch (err) {
            backupDoc.store.failed_modules.push({
              module: moduleName,
              reason: String(err || '').trim() || 'lecture module impossible'
            });
            exportedModuleCount += 1;
            setFlowCfgBackupProgress((exportedModuleCount / totalModuleCount) * 100, true, 'Export ConfigStore');
            continue;
          }
          if (modulePayload.truncated) {
            backupDoc.store.truncated_modules.push(moduleName);
          }
          const redacted = flowCfgBackupRedactModuleData(moduleName, modulePayload.data);
          backupDoc.store.modules[moduleName] = redacted.data;
          redacted.redactedFields.forEach((entry) => {
            backupDoc.store.redacted_fields.push({
              module: entry.module,
              key: entry.key
            });
          });
          exportedModuleCount += 1;
          setFlowCfgBackupProgress((exportedModuleCount / totalModuleCount) * 100, true, 'Export ConfigStore');
        }

        const truncatedErrors = backupDoc.store.truncated_modules || [];
        if (truncatedErrors.length > 0) {
          throw new Error(
            'export interrompu: modules tronqués (' + truncatedErrors.join(', ') + ').'
          );
        }

        const failedModuleErrors = (backupDoc.store.failed_modules || []).map((entry) => entry.module);

        const serialized = JSON.stringify(backupDoc, null, 2);
        const fileName = 'flowio-configstore-backup-' + flowCfgBackupIsoDateForFile(createdAt) + '.json';
        flowCfgBackupDownloadText(fileName, serialized);
        const durationMs = Date.now() - startedAt;
        setFlowCfgBackupProgress(100, true, 'Export ConfigStore');
        const failedSummary = failedModuleErrors.length > 0
          ? ' Modules ignorés: ' + failedModuleErrors.length + ' (' + failedModuleErrors.join(', ') + ').'
          : '';
        setFlowCfgBackupStatus(
          'Export terminé (' + fileName + ', ' + Math.max(1, Math.round(durationMs / 1000)) + ' s).' + failedSummary,
          'ok'
        );
      } catch (err) {
        setFlowCfgBackupStatus('Export échoué: ' + err, 'error');
      } finally {
        setFlowCfgBackupBusy(false);
      }
    }

    async function importFlowCfgBackupFromText(rawText, fileName) {
      if (flowCfgBackupBusy) return;
      setFlowCfgBackupBusy(true);
      const startedAt = Date.now();
      try {
        setFlowCfgBackupProgress(0, true, 'Import ConfigStore');
        let parsedDoc = null;
        try {
          parsedDoc = JSON.parse(String(rawText || ''));
        } catch (err) {
          throw new Error('JSON invalide.');
        }
        const backupDoc = flowCfgBackupValidateDocument(parsedDoc);
        if (!confirm('Confirmer l\'import du backup "' + (fileName || 'inconnu') + '" ?')) {
          setFlowCfgBackupStatus('Import annulé.', '');
          return;
        }

        const report = {
          modules_applied: 0,
          modules_skipped: 0,
          patches_applied: 0
        };

        const storeData = backupDoc.store;
        const moduleNames = Object.keys(storeData.modules || {}).sort((left, right) => left.localeCompare(right));
        const truncatedSet = new Set(storeData.truncated_modules || []);
        const redactedSet = flowCfgBackupBuildRedactedFieldSet(storeData.redacted_fields);
        const omittedSecrets = [];
        const importPlan = {};
        let totalPatchCount = 0;
        moduleNames.forEach((moduleName) => {
          if (truncatedSet.has(moduleName)) return;
          Object.entries(storeData.modules[moduleName]).forEach(([key, value]) => {
            if (value === flowCfgBackupRedactedToken || redactedSet.has(moduleName + '\u0000' + key)) {
              omittedSecrets.push(moduleName + '.' + key);
            }
          });
          const modulePatch = flowCfgBackupBuildModulePatch(
            moduleName,
            storeData.modules[moduleName],
            redactedSet
          );
          if (Object.keys(modulePatch).length === 0) return;
          const chunkPatches = flowCfgBackupSplitModulePatch(
            moduleName,
            modulePatch,
            flowCfgBackupPatchTargetBytes
          );
          importPlan[moduleName] = chunkPatches;
          totalPatchCount += chunkPatches.length;
        });
        let appliedPatchCount = 0;
        if (totalPatchCount === 0) {
          setFlowCfgBackupProgress(100, true, 'Import ConfigStore');
        }
        for (let moduleIndex = 0; moduleIndex < moduleNames.length; moduleIndex += 1) {
          const moduleName = moduleNames[moduleIndex];
          if (truncatedSet.has(moduleName)) {
            report.modules_skipped += 1;
            continue;
          }

          const chunkPatches = importPlan[moduleName] || [];
          if (chunkPatches.length === 0) {
            report.modules_skipped += 1;
            continue;
          }

          for (let chunkIndex = 0; chunkIndex < chunkPatches.length; chunkIndex += 1) {
            setFlowCfgBackupStatus(
              'Import ConfigStore : ' + moduleName
              + ' (' + (moduleIndex + 1) + '/' + moduleNames.length + ', patch ' + (chunkIndex + 1)
              + '/' + chunkPatches.length + ')...',
              'busy'
            );
            await flowCfgBackupApplyPatch(JSON.stringify(chunkPatches[chunkIndex]));
            report.patches_applied += 1;
            appliedPatchCount += 1;
            if (totalPatchCount > 0) {
              setFlowCfgBackupProgress((appliedPatchCount / totalPatchCount) * 100, true, 'Import ConfigStore');
            }
          }

          report.modules_applied += 1;
        }

        await ensureFlowCfgLoaded(true).catch(() => {});
        const durationMs = Date.now() - startedAt;
        setFlowCfgBackupStatus(
          'Import terminé (' + Math.max(1, Math.round(durationMs / 1000)) + ' s). '
            + report.modules_applied + ' module(s), '
            + report.patches_applied + ' patch(s), '
            + report.modules_skipped + ' module(s) ignoré(s).',
          'ok', omittedSecrets
        );
        setFlowCfgBackupProgress(100, true, 'Import ConfigStore');
      } catch (err) {
        setFlowCfgBackupStatus('Import échoué: ' + err, 'error');
      } finally {
        setFlowCfgBackupBusy(false);
        if (flowCfgImportFileInput) {
          flowCfgImportFileInput.value = '';
        }
      }
    }

    async function importFlowCfgBackupFromFile(file) {
      if (!file) return;
      const text = await file.text();
      await importFlowCfgBackupFromText(text, file.name || 'backup.json');
    }

    async function returnHomeAfterReboot(started) {
      // The old instance can still answer while its restart is queued.
      while (performance.now() - started < 120000) {
        const controller = new AbortController();
        const timer = setTimeout(() => controller.abort(), 3000);
        try {
          const response = await fetch('/api/web/meta', {cache:'no-store', signal:controller.signal});
          if (response.ok) {
            const meta = await response.json();
            if (meta.ok === true && Number.isFinite(meta.upms) && meta.upms >= 0 && meta.upms <= performance.now() - started) {
              const home = new URL(window.location.href);
              home.searchParams.set('page', 'page-dashboard');
              window.location.replace(home.href);
              return;
            }
          }
        } catch (_) {
          // A connection failure is expected during reboot.
        } finally {
          clearTimeout(timer);
        }
        await new Promise(resolve => setTimeout(resolve, 750));
      }
      throw new Error('Reboot timeout');
    }

    async function callSystemAction(target, action) {
      let endpoint = '/api/system/reboot';
      if (target === 'flow' && action === 'factory_reset') endpoint = '/api/system/factory-reset';
      else if (target === 'nextion' && action === 'reboot') endpoint = '/api/system/nextion/reboot';
      else if (target === 'local' && action === 'factory_reset') endpoint = '/api/system/factory-reset';
      const started = performance.now();
      await fetchOkJson(endpoint, { method: 'POST' }, 'échec action', fetch);
      if (target === 'flow' && action === 'factory_reset') {
        if (systemStatusText) systemStatusText.textContent = 'Reset flow.io en cours';
      } else if (target === 'nextion' && action === 'reboot') {
        if (systemStatusText) systemStatusText.textContent = 'Redémarrage Nextion';
      } else {
        if (systemStatusText) systemStatusText.textContent = 'Redémarrage flow.io';
      }
      if (target === 'local' && action === 'reboot') await returnHomeAfterReboot(started);
    }

    function clearPendingSystemAction(button) {
      if (!button) return;
      const pending = pendingSystemActionCountdowns.get(button);
      if (pending && pending.timer) {
        clearTimeout(pending.timer);
      }
      pendingSystemActionCountdowns.delete(button);
      button.disabled = false;
      button.classList.remove('is-counting-down');
      if (button.dataset.defaultHtml) {
        button.innerHTML = button.dataset.defaultHtml;
      } else {
        button.textContent = button.dataset.defaultLabel || 'Redémarrer';
      }
    }

    function startDelayedSystemAction(button, countdownLabel, actionRunner, failurePrefix) {
      if (!button || typeof actionRunner !== 'function') return;
      if (!button.dataset.defaultHtml) {
        button.dataset.defaultHtml = button.innerHTML || '';
      }
      if (!button.dataset.defaultLabel) {
        const labelNode = button.querySelector('[data-i18n]');
        const label = labelNode && labelNode.textContent
          ? String(labelNode.textContent).trim()
          : String(button.textContent || '').trim();
        button.dataset.defaultLabel = label || 'Redémarrer';
      }
      clearPendingSystemAction(button);

      let remaining = rebootActionDelaySeconds;
      button.disabled = true;
      button.classList.add('is-counting-down');
      const countdownNode = document.createElement('span');
      countdownNode.className = 'system-action-countdown';
      button.replaceChildren(countdownNode);

      const tick = () => {
        countdownNode.textContent = remaining + ' s';
        if (systemStatusText) systemStatusText.textContent = countdownLabel + ' dans ' + remaining + ' s';

        if (remaining <= 1) {
          pendingSystemActionCountdowns.delete(button);
          runAsyncTaskSafely(async () => {
            countdownNode.textContent = '…';
            try {
              await actionRunner();
            } catch (err) {
              clearPendingSystemAction(button);
              if (systemStatusText) systemStatusText.textContent = failurePrefix;
              return;
            }
            clearPendingSystemAction(button);
          });
          return;
        }

        remaining -= 1;
        const timer = setTimeout(tick, 1000);
        pendingSystemActionCountdowns.set(button, { timer });
      };

      tick();
    }

    function initUpgradeBindings() {
      bindClickAction(checkUpdatesBtn, () => checkFirmwareUpdates());
      bindClickAction(cancelUpgradeUiBtn, () => cancelUpgradeUiSession());
      bindClickAction(localReleaseSelectBtn, () => {
        if (!localReleaseFileInput) return;
        localReleaseFileInput.value = '';
        localReleaseFileInput.click();
      });
      if (localReleaseFileInput) {
        localReleaseFileInput.addEventListener('change', () => {
          const file = localReleaseFileInput.files && localReleaseFileInput.files[0]
            ? localReleaseFileInput.files[0]
            : null;
          if (file) runAsyncTaskSafely(() => installLocalRelease(file));
        });
      }
    }

    function initStatusBindings() {
      bindClickAction(flowStatusRefreshBtn, async () => {
        try {
          await refreshFlowStatus(true);
        } catch (err) {
          flowStatusChip.textContent = 'erreur lecture statut';
        }
      });
      bindClickAction(poolAiRefreshBtn, requestPoolAiInsight);
      syncPoolAiRefreshButton(false);
    }

    function initInfoBindings() {
      bindClickAction(infoSystemLoader, () => refreshInfoFlowDomain('system', true));
      bindClickAction(infoWifiLoader, () => refreshInfoFlowDomain('wifi', true));
      bindClickAction(infoMqttLoader, () => refreshInfoFlowDomain('mqtt', true));
      updateInfoLoadButtonsText();
    }

    function initCalibrationBindings() {
      if (!calibrationSensorSelect) return;

      calibrationSensorSelect.addEventListener('change', () => {
        calibrationSyncSelectionUi();
        calibrationSetStatus(tr('calibration.sensorSelected', 'Sonde sélectionnée. Chargez la configuration pour continuer.'));
      });

      bindClickAction(calibrationLoadBtn, () => loadCalibrationSensorConfig(true));

      const bindLiveFill = (button, targetInput, label) => bindClickAction(button, async () => {
        try {
          await calibrationPrefillLiveValue({
            silent: false,
            targetInput: targetInput
          });
        } catch (err) {
          calibrationSetStatus(
            tr('calibration.liveFailedFor', 'Mesure live échouée ({label}): {err}')
              .replace('{label}', label)
              .replace('{err}', String(err)),
            'error'
          );
        }
      });
      bindLiveFill(calibrationPoint1LiveBtn, calibrationPoint1Measured, 'Point 1');
      bindLiveFill(calibrationPoint2LiveBtn, calibrationPoint2Measured, 'Point 2');
      bindLiveFill(calibrationSingleLiveBtn, calibrationSingleMeasured, 'Mesure');
      bindClickAction(calibrationComputeBtn, () => runCalibrationCompute());
      bindClickAction(calibrationApplyBtn, () => applyCalibrationResult());

      calibrationSyncSelectionUi();
      calibrationSetStatus(tr('calibration.ready', 'Étalonnage prêt.'));
    }

    function initWifiBindings() {
      if (toggleWifiPassBtn && wifiPass) {
        mettreAJourEtatVisibiliteMotDePasse(
          wifiPass,
          toggleWifiPassBtn,
          tr('wifi.password.show', 'Afficher le mot de passe réseau'),
          tr('wifi.password.hide', 'Masquer le mot de passe réseau')
        );
        toggleWifiPassBtn.addEventListener('click', () => {
          basculerVisibiliteMotDePasse(
            wifiPass,
            toggleWifiPassBtn,
            tr('wifi.password.show', 'Afficher le mot de passe réseau'),
            tr('wifi.password.hide', 'Masquer le mot de passe réseau')
          );
        });
      }
      wifiSsidList.addEventListener('change', () => {
        const picked = (wifiSsidList.value || '').trim();
        if (picked.length > 0) {
          wifiSsid.value = picked;
        }
      });
      bindClickAction(scanWifiBtn, () => refreshWifiScanStatus(true));
      bindClickAction(applyWifiCfgBtn, async () => {
        try {
          await saveWifiConfig();
        } catch (err) {
          wifiConfigStatus.textContent = tr('system.action.wifiApplyFailed', 'Application réseau échouée') + ': ' + err;
        }
      });
    }

    function initSystemBindings() {
      bindClickAction(rebootDeviceActionBtn, () => {
        if (!rebootDeviceTargetSelect || !rebootDeviceActionBtn) return;
        const selected = String(rebootDeviceTargetSelect.value || 'local');
        if (!confirmRebootLaunch(selected)) return;
        const actionMap = {
          local: {
            countdown: 'Reboot flow.io',
            failure: 'Reboot flow.io échoué',
            runner: () => callSystemAction('local', 'reboot')
          },
          nextion: {
            countdown: 'Reboot Nextion',
            failure: 'Reboot Nextion échoué',
            runner: () => callSystemAction('nextion', 'reboot')
          },
          factory_reset: {
            countdown: 'Init usine flow.io',
            failure: 'Init usine flow.io échouée',
            runner: () => callSystemAction('flow', 'factory_reset')
          }
        };
        const chosen = actionMap[selected] || actionMap.local;
        startDelayedSystemAction(
          rebootDeviceActionBtn,
          chosen.countdown,
          chosen.runner,
          chosen.failure
        );
      });
      bindClickAction(factoryResetDeviceActionBtn, () => {
        if (!factoryResetDeviceActionBtn) return;
        if (!confirmRebootLaunch('factory_reset')) return;
        startDelayedSystemAction(
          factoryResetDeviceActionBtn,
          'Init usine flow.io',
          () => callSystemAction('flow', 'factory_reset'),
          'Init usine flow.io échouée'
        );
      });
    }

    async function resetFlowCfgInput() {
      // Parse the visible leaf directly: do not depend on asynchronously
      // loaded aliases. Native confirmation runs synchronously on the click.
      const display = nettoyerNomFlowCfg(currentCfgTreePath());
      const match = display.match(/^io\/input\/(?:analog\/)?a(0[0-9]|1[0-9]|2[0-3])$/i) ||
                    display.match(/^io\/input\/(?:digital\/)?i(0[0-9]|1[0-5])$/i);
      if (!match) {
        if (flowCfgStatus) flowCfgStatus.textContent =
          'Reset impossible : sélectionnez une entrée analogique ou digitale.';
        return;
      }
      const isAnalog = /(?:^|\/)a\d{2}$/i.test(display);
      const slot = Number(match[1]);
      const label = (isAnalog ? 'a' : 'i') + match[1];
      if (flowCfgLocalApplyBusyDepth > 0) {
        if (flowCfgStatus) flowCfgStatus.textContent =
          'Une application de configuration est déjà en cours.';
        return;
      }
      if (!window.confirm('Restaurer les valeurs d\'usine de ' + label +
                          ' ? Les réglages personnalisés de cette entrée seront remplacés.')) return;
      const moduleName = 'io/input/' + label;
      setFlowCfgLocalApplyBusy(true, 'Réinitialisation de ' + label + '...');
      try {
        const body = new URLSearchParams();
        body.set('slot', String(slot));
        const response = await fetchWithBusyRetry('/api/flowcfg/' +
          (isAnalog ? 'analog' : 'digital') + '/reset', {
          method: 'POST',
          headers: { 'Content-Type': 'application/x-www-form-urlencoded;charset=UTF-8' },
          body: body.toString()
        });
        const payload = await response.json().catch(() => ({}));
        if (!response.ok || payload.ok !== true) {
          const code = payload && payload.err && payload.err.code;
          throw new Error(code || 'Reset refusé (HTTP ' + response.status + ')');
        }
        clearCfgTreeNodeTextNameCache();
        await chargerFlowCfgModule(moduleName);
        renderFlowCfgTree();
        if (flowCfgStatus) flowCfgStatus.textContent =
          label + ' : valeurs d\'usine restaurées.';
      } catch (error) {
        if (flowCfgStatus) flowCfgStatus.textContent =
          'Reset de ' + label + ' échoué : ' + String(error);
      } finally {
        setFlowCfgLocalApplyBusy(false);
      }
    }

    function initConfigBindings() {
      bindClickAction(flowCfgRefreshBtn, () => ensureFlowCfgLoaded(true));
      // Do not defer the native confirmation through runAsyncTaskSafely().
      if (flowCfgResetBtn) {
        flowCfgResetBtn.addEventListener('click', () => { void resetFlowCfgInput(); });
      }
      bindClickAction(flowCfgApplyBtn, () => appliquerPrimaryCfg());
      bindClickAction(flowCfgExportBtn, () => exportFlowCfgBackup());
      bindClickAction(flowCfgImportBtn, () => {
        if (!flowCfgImportFileInput || flowCfgBackupBusy) return;
        flowCfgImportFileInput.value = '';
        flowCfgImportFileInput.click();
      });
      if (flowCfgImportFileInput) {
        flowCfgImportFileInput.addEventListener('change', () => {
          const file = flowCfgImportFileInput.files && flowCfgImportFileInput.files[0]
            ? flowCfgImportFileInput.files[0]
            : null;
          if (!file) return;
          runAsyncTaskSafely(() => importFlowCfgBackupFromFile(file));
        });
      }
    }

    function initGlobalUiBindings() {
      if (themeToggle) {
        themeToggle.addEventListener('change', () => {
          applyThemePreference(themeToggle.checked ? 'dark' : 'light', true);
        });
      }
      document.addEventListener('visibilitychange', () => {
        const activePageId = getActivePageId();
        const onUpgradePage = activePageId === 'page-system';
        const onDashboardPage = activePageId === 'page-dashboard';
        if (document.hidden || !onUpgradePage) {
          stopUpgradeStatusPolling();
        } else {
          startUpgradeStatusPolling(true);
        }
        if (document.hidden || !onDashboardPage) {
          stopPoolMeasuresTimer();
          stopPoolAiPreviewPolling();
        } else {
          startPoolMeasuresTimer();
          refreshPoolMeasures(true).catch(() => {});
        }
        if (document.hidden || activePageId !== 'page-io-summary') {
          stopIoSummaryTimer();
        } else {
          startIoSummaryTimer();
          refreshIoSummary(false).catch(() => {});
        }
        if (document.hidden || !logsOverlayOpen) {
          closeLogSocket();
          if (!logsOverlayOpen) setWsStatusText(tr('terminal.inactive', 'inactif'));
        } else if (logsOverlayOpen) {
          connectLogSocket();
        }
        if (!document.hidden && activePageId === 'page-activity-log') {
          refreshActivityLog(false).catch(() => {});
        }
        if (document.hidden || activePageId !== 'page-info') {
          stopInfoPolling();
        } else {
          startInfoPolling();
        }
        if (!document.hidden) {
          refreshWebUiLocale(true).catch(() => {});
          refreshAppHeaderWifi(true).catch(() => {});
          refreshAppHeaderTime(true).catch(() => {});
          probeHeaderReachability().catch(() => {});
        }
      });
    }

    // ---- Auth / identity ----
    let authSession = { authenticated: false, role: 'none', username: '' };

    function normalizeRole(raw) {
      const r = String(raw || '').trim().toLowerCase();
      return r === 'admin' ? 'admin' : 'operator';
    }

    function roleLabel(role) {
      if (role === 'admin') return webUiLocale === 'en' ? 'Administrator' : 'Administrateur';
      if (role === 'operator') return webUiLocale === 'en' ? 'Operator' : 'Opérateur';
      return '-';
    }

    function isAdminSession() {
      return authSession.role === 'admin';
    }

    function isAdminOnlyPage(pageId) {
      const page = document.getElementById(pageId);
      return !!(page && page.hasAttribute('data-admin-only'));
    }

    function redirectToLogin() {
      try {
        const path = window.location.pathname || '';
        if (path.indexOf('/login') !== 0) {
          window.location.href = '/login';
        }
      } catch (err) {
        window.location.href = '/login';
      }
    }

    async function loadAuthSession() {
      try {
        const res = await fetchWithBusyRetry('/api/auth/session', { cache: 'no-store' });
        const data = await res.json().catch(() => null);
        if (data && data.ok === true) {
          authSession.authenticated = !!data.authenticated;
          authSession.role = normalizeRole(data.role);
          authSession.username = String(data.username || '').trim();
        } else {
          authSession = { authenticated: false, role: 'none', username: '' };
        }
      } catch (err) {
        authSession = { authenticated: false, role: 'none', username: '' };
      }
      return authSession;
    }

    function applySessionUi() {
      document.body.setAttribute('data-role', authSession.role);

      document.querySelectorAll('[data-admin-only]').forEach((el) => {
        el.hidden = authSession.role !== 'admin';
      });
      syncRemoteDisplayPage();
      syncFactoryResetAction();

      document.querySelectorAll('[data-admin-only-action]').forEach((el) => {
        if (authSession.role === 'admin') {
          el.removeAttribute('disabled');
          el.classList.remove('admin-locked');
          el.removeAttribute('title');
        } else {
          el.setAttribute('disabled', 'disabled');
          el.classList.add('admin-locked');
          el.setAttribute('title', webUiLocale === 'en' ? 'Administrator only' : 'Réservé aux administrateurs');
        }
      });

      if (!isAdminSession()) {
        const activePageId = getActivePageId();
        if (isAdminOnlyPage(activePageId)) {
          showPage('page-dashboard');
        }
      }

      const account = document.getElementById('drawerAccount');
      if (account) {
        account.hidden = !authSession.authenticated;
      }
      if (authSession.authenticated) {
        renderAccountIdentity('account');
        renderAccountIdentity('accountDialog');
      }
    }

    function renderAccountIdentity(idPrefix) {
      const avatar = document.getElementById(idPrefix + 'Avatar');
      const name = document.getElementById(idPrefix + 'Name');
      const roleNode = document.getElementById(idPrefix + 'Role');
      if (avatar) {
        avatar.textContent = authSession.username
          ? String(Array.from(authSession.username)[0]).toUpperCase()
          : '?';
      }
      if (name) name.textContent = authSession.username || '-';
      if (roleNode) roleNode.textContent = roleLabel(authSession.role);
    }

    async function initAuth() {
      await loadAuthSession();
      applySessionUi();
    }

    async function logoutSession() {
      try {
        await fetchWithBusyRetry('/api/auth/logout', { method: 'POST', cache: 'no-store' });
      } catch (err) {}
      redirectToLogin();
    }

    // ---- Sliding session cookie ----
    const sessionRefreshMinIntervalMs = 5 * 60 * 1000;
    const sessionRefreshIntervalMs = 30 * 60 * 1000;
    let lastSessionRefreshAt = 0;
    let sessionRefreshInFlight = false;

    async function refreshSessionCookie(force) {
      if (!authSession.authenticated) return false;
      if (!force && Date.now() - lastSessionRefreshAt < sessionRefreshMinIntervalMs) return false;
      if (sessionRefreshInFlight) return false;
      sessionRefreshInFlight = true;
      try {
        const res = await fetchWithBusyRetry('/api/auth/refresh', { method: 'POST', cache: 'no-store' });
        lastSessionRefreshAt = Date.now();
        return !!(res && res.ok);
      } catch (err) {
        return false;
      } finally {
        sessionRefreshInFlight = false;
      }
    }

    function initSessionRefresh() {
      ['pointerdown', 'keydown'].forEach((type) => {
        document.addEventListener(type, () => {
          refreshSessionCookie(false).catch(() => {});
        }, { passive: true });
      });
      window.setInterval(() => {
        if (!document.hidden) refreshSessionCookie(false).catch(() => {});
      }, sessionRefreshIntervalMs);
      document.addEventListener('visibilitychange', () => {
        if (!document.hidden) refreshSessionCookie(false).catch(() => {});
      });
    }

    // ---- Users management ----
    let userFormEditingUsername = '';

    function usersFormBody(data) {
      const body = new URLSearchParams();
      Object.keys(data).forEach((k) => {
        if (data[k] !== undefined && data[k] !== null) body.set(k, data[k]);
      });
      return body;
    }

    function usersListEl() { return document.getElementById('usersList'); }
    function usersListStatusEl() { return document.getElementById('usersListStatus'); }
    function userFormCardEl() { return document.getElementById('userFormCard'); }
    function userFormTitleEl() { return document.getElementById('userFormTitle'); }
    function userUsernameEl() { return document.getElementById('userUsername'); }
    function userPasswordEl() { return document.getElementById('userPassword'); }
    function userRoleSelectEl() { return document.getElementById('userRoleSelect'); }
    function userFormStatusEl() { return document.getElementById('userFormStatus'); }
    function ownPasswordEl() { return document.getElementById('ownPassword'); }
    function ownPasswordStatusEl() { return document.getElementById('ownPasswordStatus'); }

    async function refreshUsersList() {
      const list = usersListEl();
      const status = usersListStatusEl();
      if (!list) return;
      try {
        const res = await fetchWithBusyRetry('/api/auth/users', { cache: 'no-store' });
        const data = await res.json().catch(() => null);
        if (!res.ok || !data || data.ok !== true) {
          if (status) status.textContent = extractApiErrorMessage(data, tr('users.status.error', 'Erreur'));
          if (list) list.innerHTML = '';
          return;
        }
        const accounts = Array.isArray(data.accounts) ? data.accounts : [];
        if (status) status.textContent = '';
        if (list) {
          if (accounts.length === 0) {
            list.innerHTML = '<div class="users-empty">' + tr('users.empty', 'Aucun compte enregistré.') + '</div>';
          } else {
            list.innerHTML = '';
            accounts.forEach((account) => list.appendChild(buildUsersRow(account)));
          }
        }
      } catch (err) {
        if (status) status.textContent = tr('users.status.error', 'Erreur');
      }
    }

    function buildUsersRow(account) {
      const row = document.createElement('div');
      row.className = 'users-row';

      const avatar = document.createElement('span');
      avatar.className = 'users-avatar';
      avatar.textContent = account.username ? String(Array.from(String(account.username))[0]).toUpperCase() : '?';

      const copy = document.createElement('div');
      copy.className = 'users-copy';
      const uname = document.createElement('div');
      uname.className = 'users-username';
      uname.textContent = account.username;
      const roleNode = document.createElement('div');
      roleNode.className = 'users-role';
      const roleValue = normalizeRole(account.role);
      const badge = document.createElement('span');
      badge.className = 'role-badge' + (roleValue === 'admin' ? ' admin' : '');
      badge.textContent = roleLabel(roleValue);
      roleNode.appendChild(badge);
      copy.appendChild(uname);
      copy.appendChild(roleNode);

      const actions = document.createElement('div');
      actions.className = 'users-actions';
      const editBtn = document.createElement('button');
      editBtn.type = 'button';
      editBtn.className = 'btn-tonal';
      editBtn.textContent = tr('users.actions.edit', 'Modifier');
      editBtn.addEventListener('click', () => openUserForm(account.username, roleValue));
      const delBtn = document.createElement('button');
      delBtn.type = 'button';
      delBtn.className = 'btn-tonal danger-action';
      delBtn.textContent = tr('users.actions.delete', 'Supprimer');
      delBtn.addEventListener('click', () => deleteUser(account.username));
      actions.appendChild(editBtn);
      actions.appendChild(delBtn);

      row.appendChild(avatar);
      row.appendChild(copy);
      row.appendChild(actions);
      return row;
    }

    function openUserForm(username, roleValue) {
      const card = userFormCardEl();
      if (!card) return;
      userFormEditingUsername = username || '';
      if (userFormTitleEl()) {
        userFormTitleEl().textContent = userFormEditingUsername
          ? tr('users.form.edit', 'Modifier le compte')
          : tr('users.form.add', 'Ajouter un compte');
      }
      if (userUsernameEl()) {
        userUsernameEl().value = userFormEditingUsername;
        userUsernameEl().disabled = !!userFormEditingUsername;
      }
      if (userPasswordEl()) userPasswordEl().value = '';
      if (userRoleSelectEl()) userRoleSelectEl().value = roleValue || 'operator';
      if (userFormStatusEl()) userFormStatusEl().textContent = '';
      card.hidden = false;
    }

    function closeUserForm() {
      userFormEditingUsername = '';
      const card = userFormCardEl();
      if (card) card.hidden = true;
    }

    async function saveUser() {
      const username = userUsernameEl() ? String(userUsernameEl().value || '').trim() : '';
      const password = userPasswordEl() ? String(userPasswordEl().value || '') : '';
      const role = userRoleSelectEl() ? userRoleSelectEl().value : 'operator';
      const status = userFormStatusEl();
      if (!username) {
        if (status) status.textContent = tr('users.form.username', 'Identifiant');
        return;
      }
      const body = usersFormBody({ username: username, password: password, role: role });
      let res;
      try {
        res = await fetchWithBusyRetry('/api/auth/users', { method: 'POST', body: body, cache: 'no-store' });
      } catch (err) {
        if (status) status.textContent = tr('users.status.error', 'Erreur');
        return;
      }
      const data = await res.json().catch(() => null);
      if (res.ok && data && data.ok === true) {
        if (status) status.textContent = tr('users.status.saved', 'Compte enregistré.');
        closeUserForm();
        refreshUsersList();
      } else if (status) {
        status.textContent = extractApiErrorMessage(data, tr('users.status.error', 'Erreur'));
      }
    }

    async function deleteUser(username) {
      const label = tr('users.confirmDelete', 'Supprimer le compte ?').replace('{username}', username);
      if (!window.confirm(label)) return;
      const body = usersFormBody({ username: username });
      try {
        const res = await fetchWithBusyRetry('/api/auth/users/delete', { method: 'POST', body: body, cache: 'no-store' });
        const data = await res.json().catch(() => null);
        if (res.ok && data && data.ok === true) {
          refreshUsersList();
        } else {
          const status = usersListStatusEl();
          if (status) status.textContent = extractApiErrorMessage(data, tr('users.status.error', 'Erreur'));
        }
      } catch (err) {
        const status = usersListStatusEl();
        if (status) status.textContent = tr('users.status.error', 'Erreur');
      }
    }

    async function changeOwnPassword() {
      const password = ownPasswordEl() ? String(ownPasswordEl().value || '') : '';
      const status = ownPasswordStatusEl();
      if (!password) return;
      const body = usersFormBody({ password: password });
      try {
        const res = await fetchWithBusyRetry('/api/auth/password', { method: 'POST', body: body, cache: 'no-store' });
        const data = await res.json().catch(() => null);
        if (res.ok && data && data.ok === true) {
          if (status) status.textContent = tr('users.status.passwordChanged', 'Mot de passe mis à jour.');
          if (ownPasswordEl()) ownPasswordEl().value = '';
        } else if (status) {
          status.textContent = extractApiErrorMessage(data, tr('users.status.error', 'Erreur'));
        }
      } catch (err) {
        if (status) status.textContent = tr('users.status.error', 'Erreur');
      }
    }

    function openAccountDialog() {
      const dialog = document.getElementById('accountDialog');
      if (!dialog) return;
      if (ownPasswordEl()) ownPasswordEl().value = '';
      if (ownPasswordStatusEl()) ownPasswordStatusEl().textContent = '';
      if (typeof dialog.showModal === 'function') {
        dialog.showModal();
      } else {
        dialog.setAttribute('open', 'open');
      }
    }

    function closeAccountDialog() {
      const dialog = document.getElementById('accountDialog');
      if (!dialog) return;
      if (typeof dialog.close === 'function' && dialog.open) {
        dialog.close();
      } else {
        dialog.removeAttribute('open');
      }
    }

    function initDerivedValuesBindings() {
      bindClickAction(document.getElementById('derivedValuesReload'), () => loadDerivedValues(true));
      bindClickAction(document.getElementById('derivedValuesApply'), () => applyDerivedValues());
    }

    function initUsersBindings() {
      bindClickAction(document.getElementById('usersAddBtn'), () => openUserForm('', 'operator'));
      bindClickAction(document.getElementById('userCancelBtn'), closeUserForm);
      bindClickAction(document.getElementById('userSaveBtn'), saveUser);
      bindClickAction(document.getElementById('ownPasswordBtn'), changeOwnPassword);
      bindClickAction(document.getElementById('accountProfile'), openAccountDialog);
      bindClickAction(document.getElementById('accountDialogClose'), closeAccountDialog);
      bindClickAction(document.getElementById('accountLogout'), logoutSession);
    }

    initUpgradeBindings();
    initStatusBindings();
    initInfoBindings();
    initCalibrationBindings();
    initWifiBindings();
    initSystemBindings();
    initConfigBindings();
    initGlobalUiBindings();
    initDerivedValuesBindings();
    initUsersBindings();
    initSessionRefresh();
    const authReady = initAuth().catch(() => {});

    applyThemePreference(currentThemePreference(), false);
    applyWebUiLocale(webUiLocale);
    syncMenuIconFallbacks();
    renderUpgradeJourney(readUpgradeUiSession() || { phase: 'idle', target: '', detail: tr('updates.none', 'Aucune opération en cours.') });
    refreshWebUiLocale(true).catch(() => {});
    resumeUpgradeReconnectFlow();
    startAppHeaderClock();
    startHeaderReachabilityProbe();
    const startInitialUi = async () => {
      await authReady;
      const initialPageId = resolveInitialPageId();
      refreshAppHeader(initialPageId);
      await loadWebMeta({ deferVisualPreferences: initialPageId === 'page-dashboard' }).catch(() => {});
      refreshAppHeaderWifi(true).catch(() => {});
      refreshAppHeaderTime(true).catch(() => {});
      showPage(initialPageId, { deferHeavyMs: initialPageId === 'page-dashboard' ? 0 : 260 });
    };
    if (typeof window.requestAnimationFrame === 'function') {
      window.requestAnimationFrame(() => {
        startInitialUi().catch(() => {});
      });
    } else {
      setTimeout(() => {
        startInitialUi().catch(() => {});
      }, 16);
    }
