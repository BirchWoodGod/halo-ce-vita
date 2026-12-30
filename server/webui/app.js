// The dedicated server's web admin page (server/docs/admin.md): the control
// API's endpoints, with a session cookie instead of a bearer token. Every
// state-changing request carries the session's CSRF token. Text from the
// server is only ever set as text (textContent), never as HTML.
'use strict';

(function () {
  const POLL_STATUS_MS = 5000;
  const POLL_LOG_MS = 2000;
  const LOG_KEEP = 1500;

  let csrf = '';
  let session = null;
  let tab = 'status';
  let timer = 0;
  let logNext = 0;
  let maps = null;
  // (Play now's game types as last listed)
  let typeNames = '';
  let linkState = '';
  // (GET /v1/hello: whether the server has an owner yet, and whether it
  // waits for its first-run setup)
  let hello = {};
  // (how often the link's state is asked for while it waits for the site)
  const POLL_LINK_MS = 2000;
  const NUDGE_KEY = 'chupathingy-totp-later';

  const $ = (id) => document.getElementById(id);

  function element(tag, text, className) {
    const node = document.createElement(tag);
    if (text !== undefined && text !== null) node.textContent = String(text);
    if (className) node.className = className;
    return node;
  }

  function button(text, className, onClick) {
    const node = element('button', text, className);
    node.type = 'button';
    node.addEventListener('click', onClick);
    return node;
  }

  // a word of a command line (port/common/server/host/command_line.c): quoted, with \ and " escaped
  function quote(text) {
    return '"' + String(text).replace(/\\/g, '\\\\').replace(/"/g, '\\"') + '"';
  }

  function duration(seconds) {
    if (seconds === null || seconds === undefined) return 'forever';
    if (seconds <= 0) return 'over';
    const days = Math.floor(seconds / 86400);
    const hours = Math.floor((seconds % 86400) / 3600);
    const minutes = Math.floor((seconds % 3600) / 60);
    if (days) return days + 'd ' + hours + 'h';
    if (hours) return hours + 'h ' + minutes + 'm';
    return Math.max(minutes, 1) + 'm';
  }

  // ---------- requests

  class Unauthorized extends Error {}

  async function api(path, options) {
    const init = { credentials: 'same-origin', cache: 'no-store', headers: {} };
    if (options && options.body !== undefined) {
      init.method = 'POST';
      init.headers['Content-Type'] = 'application/json';
      init.headers['X-CSRF-Token'] = csrf;
      init.body = JSON.stringify(options.body);
    }
    if (options && options.background) init.headers['X-Background'] = '1';
    const response = await fetch(path, init);
    let data = null;
    try {
      data = await response.json();
    } catch (error) {
      data = null;
    }
    if (response.status === 401) throw new Unauthorized((data && data.error) || 'log in again');
    if (!response.ok) throw new Error((data && data.error) || response.status + ' ' + response.statusText);
    return data;
  }

  async function command(line) {
    const result = await api('/v1/command', { body: { command: line } });
    show(result.output.trim() || (result.ok ? 'done' : 'failed'), !result.ok);
    return result.ok;
  }

  function show(text, bad) {
    const notice = $('notice');
    notice.textContent = text;
    notice.classList.toggle('bad', !!bad);
    notice.hidden = !text;
  }

  function failed(error) {
    if (error instanceof Unauthorized) {
      loggedOut(error.message);
      return;
    }
    show(error.message, true);
  }

  // a confirmation in the page (a <dialog>, never the browser's own)
  // (with a duration and a reason, an object { duration, reason })
  function confirmAction(text, okText, withDuration, withReason, withShared) {
    return new Promise((resolve) => {
      const dialog = $('confirm');
      // (the shared bans file's choice: an admin's, on a server that has one)
      $('confirm-shared-label').hidden = !withShared;
      $('confirm-shared').checked = false;
      $('confirm-text').textContent = text;
      $('confirm-ok').textContent = okText;
      $('confirm-duration-label').hidden = !withDuration;
      $('confirm-reason-label').hidden = !withReason;
      $('confirm-reason').value = '';
      // (a ban for longer than 7 days, or for ever, is an admin's)
      const full = can(0x010);
      $('confirm-duration').querySelectorAll('option').forEach((node) => {
        node.disabled = !!node.dataset.full && !full;
      });
      if ($('confirm-duration').selectedOptions[0].disabled) $('confirm-duration').value = '1d';
      dialog.returnValue = '';
      dialog.addEventListener('close', function done() {
        dialog.removeEventListener('close', done);
        if (dialog.returnValue !== 'ok') return resolve(null);
        if (!withDuration && !withReason) return resolve(true);
        resolve({ duration: $('confirm-duration').value, reason: $('confirm-reason').value.trim(),
          shared: !!withShared && $('confirm-shared').checked });
      });
      dialog.showModal();
    });
  }

  // whether the session's role has a permission (control_roles.h)
  function can(permission) {
    return !!session && !session.restricted && (session.permissions & permission) === permission;
  }

  // ---------- login

  function loggedOut(message) {
    csrf = '';
    session = null;
    stopPolling();
    $('app').hidden = true;
    $('who').hidden = true;
    $('setup').hidden = true;
    $('first-run').hidden = true;
    $('login').hidden = false;
    $('login-error').textContent = message || '';
    $('user').focus();
  }

  function loggedIn(data) {
    session = data;
    csrf = data.csrf;
    $('who-name').textContent = data.name + ' (' + data.role + ')';
    $('who').hidden = false;
    $('login').hidden = true;
    $('setup').hidden = true;
    $('first-run').hidden = true;
    $('app').hidden = false;
    // (the tabs a role has)
    document.querySelectorAll('.tabs button').forEach((node) => {
      const needs = parseInt(node.dataset.needs || '0', 10);
      node.hidden = (needs && !can(needs)) || (node.dataset.tab === 'account' && data.kind !== 'account') ||
        !panelsOf(node.dataset.tab).length;
    });
    show(data.restricted ? 'This server requires a second factor: set one up under My account first.' : '');
    nudge();
    select(data.restricted ? 'account' : (location.hash.slice(1) || 'status'));
    // (a server waiting for its first-run setup: the owner finishes it first)
    getHello().then(() => {
      if (hello.waiting && session === data && can(0x100) && !data.restricted) showFirstRun();
    });
  }

  async function getHello() {
    try {
      const response = await fetch('/v1/hello', { cache: 'no-store' });
      hello = (await response.json()) || {};
    } catch (error) {
      hello = {};
    }
    return hello;
  }

  // ---------- first-run setup (a server started with no playlist waits to
  // host until its owner has chosen its name, players and playlist)

  function playlistLabel(name) {
    const words = String(name).replace(/[_-]+/g, ' ').trim();
    return words.charAt(0).toUpperCase() + words.slice(1);
  }

  async function showFirstRun() {
    stopPolling();
    $('app').hidden = true;
    $('first-run').hidden = false;
    $('first-run-server').hidden = false;
    $('first-run-link').hidden = true;
    $('first-run-error').textContent = '';
    try {
      const [settings, lists] = await Promise.all([api('/v1/settings'), api('/v1/playlists')]);
      const entries = settings.settings || [];
      const find = (key) => entries.find((entry) => entry.key === key) || {};
      const name = find('name');
      const most = find('maximum_players');
      const shown = find('public');
      $('first-run-name').value = name.value && name.value !== 'Dedicated' ? name.value : '';
      $('first-run-players').value = most.value || '12';
      if (most.maximum) $('first-run-players').max = most.maximum;
      $('first-run-public').checked = shown.value !== 'false';
      // (a value from the server's environment wins when it starts)
      const fixed = [name, most, shown].filter((entry) => entry.environment);
      fixed.forEach((entry) => {
        const field = { name: 'first-run-name', maximum_players: 'first-run-players', public: 'first-run-public' }[entry.key];
        $(field).disabled = true;
      });
      $('first-run-fixed').hidden = !fixed.length;
      $('first-run-fixed').textContent = fixed.length
        ? fixed.map((entry) => entry.label || entry.key).join(' and ') + ': set in the server\'s environment (' +
          fixed.map((entry) => entry.environment_variable).join(', ') + ').'
        : '';
      const playlists = (lists.playlists || []).filter((list) => list.entries > 0);
      $('first-run-playlist').replaceChildren(...playlists.map((list) => {
        return option(list.name, playlistLabel(list.name) + ' (' + list.entries + (list.entries === 1 ? ' game)' : ' games)'));
      }));
      const active = playlists.find((list) => list.active);
      if (active) $('first-run-playlist').value = active.name;
      firstRunGames();
      $('first-run-name').focus();
    } catch (error) {
      if (error instanceof Unauthorized) return loggedOut(error.message);
      $('first-run-error').textContent = error.message;
    }
  }

  // the chosen playlist's games, under its select
  async function firstRunGames() {
    const name = $('first-run-playlist').value;
    const games = $('first-run-games');
    if (!name) {
      games.replaceChildren();
      return;
    }
    try {
      const list = await query('sv_playlist ' + name);
      if ($('first-run-playlist').value !== name) return;
      games.replaceChildren(...(list.entries || []).map((entry) => {
        return element('li', typeWords(entry.game_type) + ' on ' + entry.map);
      }));
    } catch (error) {
      if (error instanceof Unauthorized) return loggedOut(error.message);
      games.replaceChildren();
    }
  }

  async function firstRunStart(event) {
    event.preventDefault();
    $('first-run-error').textContent = '';
    const name = $('first-run-name').value.trim();
    const most = parseInt($('first-run-players').value, 10);
    const maximum = parseInt($('first-run-players').max, 10) || 128;
    if (!(most >= 1 && most <= maximum)) {
      $('first-run-error').textContent = 'Most players is a number from 1 to ' + maximum + '.';
      return;
    }
    const lines = [];
    if (!$('first-run-name').disabled) lines.push('sv_name ' + quote(name));
    if (!$('first-run-players').disabled) lines.push('sv_maxplayers ' + most);
    if (!$('first-run-public').disabled) lines.push('sv_set public ' + ($('first-run-public').checked ? 'true' : 'false'));
    if ($('first-run-playlist').value) lines.push('sv_playlist_use ' + $('first-run-playlist').value);
    // (a new server's welcome, once one is set, reaches every player)
    lines.push('sv_set welcome_everyone true');
    try {
      for (const line of lines) {
        const result = await api('/v1/command', { body: { command: line } });
        if (!result.ok) throw new Error(result.output.trim() || 'it failed');
      }
      await api('/v1/setup/start', { body: {} });
      hello.waiting = false;
      $('first-run-server').hidden = true;
      $('first-run-link').hidden = false;
      $('first-run-link-go').focus();
    } catch (error) {
      if (error instanceof Unauthorized) return loggedOut(error.message);
      $('first-run-error').textContent = error.message;
    }
  }

  function firstRunDone(next) {
    $('first-run').hidden = true;
    $('app').hidden = false;
    select(next || 'status');
  }

  async function firstRunLink() {
    try {
      await command('sv_link');
      linkState = 'linking';
      firstRunDone('settings');
    } catch (error) {
      if (error instanceof Unauthorized) return loggedOut(error.message);
      firstRunDone('settings');
      failed(error);
    }
  }

  // an owner's account without a second factor is reminded on every page
  // until it has one ("Not now" puts it off for a week, in this browser);
  // never on a panel reached on this machine alone (its own address, or an
  // SSH tunnel's), where only its host gets to the login
  function nudge() {
    const local = ['127.0.0.1', 'localhost', '[::1]'].includes(location.hostname);
    let later = 0;
    try {
      later = parseInt(localStorage.getItem(NUDGE_KEY + ':' + session.name) || '0', 10);
    } catch (error) {
      later = 0;
    }
    $('totp-nudge').hidden = !session || session.kind !== 'account' || session.role !== 'owner' || !!session.totp ||
      !!session.restricted || local || Date.now() < later;
  }

  function nudgeLater() {
    try {
      localStorage.setItem(NUDGE_KEY + ':' + session.name, String(Date.now() + 7 * 86400 * 1000));
    } catch (error) {
      // (no storage: hidden until the next login)
    }
    $('totp-nudge').hidden = true;
  }

  async function post(path, body) {
    const response = await fetch(path, {
      method: 'POST',
      credentials: 'same-origin',
      cache: 'no-store',
      headers: { 'Content-Type': 'application/json' },
      body: JSON.stringify(body),
    });
    const data = await response.json().catch(() => null);
    return { response: response, data: data };
  }

  async function login(event) {
    event.preventDefault();
    const body = { user: $('user').value.trim(), password: $('password').value };
    if (!$('code').hidden && $('code').value.trim()) body.code = $('code').value.trim();
    $('login-error').textContent = '';
    try {
      const { response, data } = await post('/v1/login', body);
      if (response.status === 401 && data && data.need_code) {
        $('code').hidden = false;
        $('code-label').hidden = false;
        $('code').value = '';
        $('code').focus();
        if (body.code) $('login-error').textContent = data.error;
        return;
      }
      if (!response.ok) throw new Error((data && data.error) || 'the login failed');
      $('password').value = '';
      $('code').value = '';
      loggedIn(data);
    } catch (error) {
      $('login-error').textContent = error.message;
    }
  }

  async function tokenLogin(event) {
    event.preventDefault();
    const token = $('token').value.trim();
    $('token').value = '';
    try {
      const { response, data } = await post('/v1/login', { token: token });
      if (!response.ok) throw new Error((data && data.error) || 'the login failed');
      loggedIn(data);
    } catch (error) {
      $('login-error').textContent = error.message;
    }
  }

  // the first owner's setup, or an invitation (#setup=..., #invite=...)
  function showSetup(kind, code) {
    $('login').hidden = true;
    $('setup').hidden = false;
    $('setup-code').value = code;
    $('setup-form').dataset.kind = kind;
    $('setup-title').textContent = kind === 'setup' ? 'Make your account' : 'Accept an invitation';
    $('setup-hint').textContent = kind === 'setup'
      ? 'Enter the one-time code from the server\'s output, or from control_setup_code.txt in its data folder. Then choose a name and a password of at least 8 characters.'
      : 'Choose a name and a password of at least 8 characters (for a password reset, your account\'s name).';
    history.replaceState(null, '', location.pathname);
    $(code ? 'setup-user' : 'setup-code').focus();
  }

  async function setup(event) {
    event.preventDefault();
    const kind = $('setup-form').dataset.kind;
    $('setup-error').textContent = '';
    try {
      const { response, data } = await post(kind === 'setup' ? '/v1/setup' : '/v1/invite', {
        code: $('setup-code').value.trim(), user: $('setup-user').value.trim(), password: $('setup-password').value,
      });
      if (!response.ok) throw new Error((data && data.error) || 'it failed');
      const user = $('setup-user').value.trim();
      const password = $('setup-password').value;
      $('setup-password').value = '';
      $('user').value = user;
      // (the new account logged in at once; else the login form)
      const login = await post('/v1/login', { user: user, password: password });
      if (login.response.ok && login.data) return loggedIn(login.data);
      loggedOut(data.message);
    } catch (error) {
      $('setup-error').textContent = error.message;
    }
  }

  async function logout() {
    try {
      await api('/v1/logout', { body: {} });
    } catch (error) {
      // (logged out either way)
    }
    loggedOut('Logged out.');
  }

  // ---------- tabs

  const loaders = {
    // (by panel: a tab loads each of its panels, panelsOf)
    status: loadStatus,
    players: loadPlayers,
    maps: loadMaps,
    reports: loadReports,
    bans: loadBans,
    history: loadHistory,
    log: loadLog,
    playlists: loadPlaylists,
    gametypes: loadGametypes,
    settings: loadSettings,
    people: loadPeople,
    audit: loadAudit,
    account: loadAccount,
  };

  // a tab's panels the role may see, in the page's order: its own, and
  // those that name it (data-in), each with its own data-needs
  function panelsOf(name) {
    return Array.from(document.querySelectorAll('[data-panel]')).filter((node) => {
      const needs = parseInt(node.dataset.needs || '0', 10);
      return (node.dataset.in || node.dataset.panel) === name && !(needs && session && !can(needs));
    }).map((node) => node.dataset.panel);
  }

  // a panel's own name (an old link's #bans, #history) opens its tab, at it
  function select(name) {
    const panel = loaders[name] ? document.querySelector('[data-panel="' + name + '"]') : null;
    const wanted = panel && panel.dataset.in ? name : '';
    if (wanted) name = panel.dataset.in;
    else if (!document.querySelector('.tabs [data-tab="' + name + '"]')) name = 'status';
    tab = name;
    if (location.hash.slice(1) !== name) history.replaceState(null, '', '#' + name);
    document.querySelectorAll('.tabs button').forEach((node) => {
      node.setAttribute('aria-selected', node.dataset.tab === name ? 'true' : 'false');
    });
    const shown = panelsOf(name);
    document.querySelectorAll('[data-panel]').forEach((node) => {
      node.hidden = !shown.includes(node.dataset.panel);
    });
    show('');
    refresh(false).then(() => {
      if (wanted && tab === name) document.querySelector('[data-panel="' + wanted + '"]').scrollIntoView({ block: 'start' });
    });
  }

  function stopPolling() {
    clearTimeout(timer);
    timer = 0;
  }

  // the tab's data now, then again every few seconds while the page is seen
  async function refresh(background) {
    stopPolling();
    if (!csrf) return;
    const current = tab;
    // (every panel of the tab; a background refresh, the first alone: the
    // status, the players or the log)
    // (one panel's failure leaves the others shown)
    const panels = panelsOf(current);
    for (const name of background ? panels.slice(0, 1) : panels) {
      try {
        await loaders[name](background);
      } catch (error) {
        failed(error);
        if (error instanceof Unauthorized) return;
      }
      if (current !== tab) break;
    }
    const linking = current === 'settings' && linkState === 'linking';
    if (csrf && current === tab && (current === 'status' || current === 'players' || current === 'log' || linking)) {
      // (not while the page is hidden: showing it again refreshes)
      timer = setTimeout(() => {
        timer = 0;
        if (!document.hidden) refresh(true);
      }, current === 'log' ? POLL_LOG_MS : linking ? POLL_LINK_MS : POLL_STATUS_MS);
    }
  }

  // ---------- status

  async function loadStatus(background) {
    const status = await api('/v1/status', { background: background });
    const facts = $('status-facts');
    const rows = [
      ['Name', status.name],
      ['State', ({ lobby: 'Lobby', loading: 'Loading', in_game: 'In game', postgame: 'Carnage report' })[status.state] || 'Starting'],
      ['Map', status.map],
      ['Game type', status.game_type + (status.chosen ? ' (chosen)' : '')],
      ['Next', status.next_map ? status.next_map + ', ' + status.next_game_type : 'the playlist\'s next entry'],
      ['Players', status.players + ' of ' + status.maximum_players],
      ['Playlist', status.playlist + ', entry ' + status.entry + ' of ' + status.entries],
      ['Public', status.public ? 'yes' : 'no'],
      ['Uptime', duration(status.uptime_seconds)],
      ['Version', status.version + ' (network ' + status.network_version + ')'],
    ];
    if (status.skipped) rows.push(['Last skipped', status.skipped]);
    if (status.locked !== undefined) rows.push(['Joins', status.locked ? 'Locked' : 'Open']);
    if (status.late_join_hold !== undefined) rows.push(['Late joiners', status.late_join_hold ? 'Wait for the next game' : 'Spawn at once']);
    if (status.open_reports) rows.push(['Reports', status.open_reports + ' open']);
    facts.replaceChildren();
    rows.forEach(([name, value]) => {
      facts.append(element('dt', name), element('dd', value));
    });
    showReportsBadge(status.open_reports || 0);
    const lock = $('lock-controls');
    lock.hidden = status.locked === undefined || !can(0x004);
    $('lock-toggle').textContent = status.locked ? 'Unlock joins' : 'Lock joins';
    $('lock-toggle').dataset.locked = status.locked ? '1' : '';
    showJoin(status);
  }

  function showReportsBadge(open) {
    const badge = $('reports-badge');
    badge.textContent = open ? String(open) : '';
    badge.hidden = !open;
  }

  async function toggleLock() {
    const locked = $('lock-toggle').dataset.locked === '1';
    if (!locked && !(await confirmAction('Lock joins? Nobody new can join until you unlock. Players in the game stay.', 'Lock'))) return;
    try {
      await command(locked ? 'sv_unlock' : 'sv_lock');
      await loadStatus();
    } catch (error) {
      failed(error);
    }
  }

  // ---------- reports

  const REPORT_REASONS = { 1: 'Cheating', 2: 'Abuse', 3: 'Griefing', 4: 'Name', 5: 'Other' };

  function reportPlayer(player) {
    const text = player.name + (player.handle ? ' @' + player.handle : '') + (player.delta ? '' : ' (OpenCE)');
    return text;
  }

  async function loadReports() {
    const [data, players] = await Promise.all([api('/v1/reports'), api('/v1/players').catch(() => null)]);
    const showClosed = $('reports-closed').checked;
    const body = $('reports-body');
    const list = data.reports.filter((report) => showClosed || !report.closed);
    $('reports-count').textContent = String(data.open);
    showReportsBadge(data.open);
    body.replaceChildren();
    if (!list.length) {
      const row = element('tr');
      const cell = element('td', showClosed ? 'No reports' : 'No open reports', 'empty');
      cell.colSpan = 9;
      row.append(cell);
      body.append(row);
      return;
    }
    list.forEach((report) => {
      const row = element('tr', null, report.closed ? 'closed' : '');
      const evidence = report.evidence;
      const refused = evidence.movement + evidence.vehicle + evidence.hits + evidence.clock;
      const refusedCell = element('td', String(refused), 'num');
      refusedCell.title = 'movement ' + evidence.movement + ', vehicle ' + evidence.vehicle + ', hits ' + evidence.hits + ', clock ' + evidence.clock;
      const clip = element('td', report.clip ? 'On the site' : '-');
      const actions = element('td', null, 'actions');
      // (the reported player, if still in the game by the same name and number)
      const here = players && players.players.find((player) => player.number === report.player && player.name === report.target.name);
      if (!report.closed) {
        if (here && can(0x002)) actions.append(button('Warn', 'small', () => reportAct(report, 'sv_warn ' + here.number + ' ' + quote('Reported for ' + (REPORT_REASONS[report.reason] || 'something').toLowerCase()))));
        if (here && can(0x004)) actions.append(button('Kick', 'small', () => reportAct(report, 'sv_kick ' + here.number + ' ' + quote('Reported'))));
        if (here && can(0x008)) actions.append(button('Ban 1 day', 'small', () => reportAct(report, 'sv_ban ' + here.number + ' 1d ' + quote('Reported'))));
        if (!here && report.target.account && can(0x008)) actions.append(button('Ban account 1 day', 'small', () => reportAct(report, 'sv_ban_account ' + report.target.account + ' 1d ' + quote('Reported'))));
        actions.append(button('Close', 'small', () => closeReport(report)));
      } else {
        actions.append(element('span', 'Closed by ' + (report.closed_by || '-'), 'hint'));
      }
      row.append(
        element('td', String(report.id), 'num'),
        element('td', new Date(report.time * 1000).toLocaleString()),
        element('td', reportPlayer(report.target)),
        element('td', REPORT_REASONS[report.reason] || '?'),
        element('td', reportPlayer(report.reporter)),
        element('td', report.map + (report.game_type ? ', ' + report.game_type : '')),
        refusedCell,
        clip,
        actions,
      );
      body.append(row);
    });
  }

  async function reportAct(report, line) {
    if (!(await confirmAction('Run "' + line + '" for report #' + report.id + '?', 'Do it'))) return;
    try {
      await command(line);
      await command('sv_report_close ' + report.id);
      await loadReports();
    } catch (error) {
      failed(error);
    }
  }

  async function closeReport(report) {
    try {
      await command('sv_report_close ' + report.id);
      await loadReports();
    } catch (error) {
      failed(error);
    }
  }

  // ---------- can people join? (sv_status's reach: ports and states only)

  const HOST_GUIDE = 'https://stats.chupathingy.org/host#ports';

  function joinFacts(status) {
    const reach = status.reach;
    const port = 'UDP ' + reach.port;
    const rows = [];
    if (!reach.internet) {
      rows.push(['Internet play', 'Off (network.online)', 'no']);
    } else {
      rows.push(['Internet play', reach.port_fixed ? port : port + ' (a new port each start)', reach.port_fixed ? 'good' : 'maybe']);
      rows.push(['Router (UPnP)', ...(({
        forwarded: ['Forwarded the port', 'good'],
        not_asked: ['Not asked yet', ''],
        no_router: ['No router answered', ''],
        refused: ['The router said no', 'maybe'],
        off: ['Off (network.allow_upnp)', ''],
      })[reach.upnp] || [reach.upnp, ''])]);
      rows.push(['Network', ...(({
        open: ['Most players can reach it', 'good'],
        strict: ['Strict: players on strict networks can\'t get in', 'no'],
        checking: ['Checking...', ''],
        unknown: ['Couldn\'t check (no STUN server answered)', 'maybe'],
      })[reach.nat] || [reach.nat, ''])]);
    }
    const failed = reach.listing_status ? 'the game list said no (HTTP ' + reach.listing_status + ')' :
      'couldn\'t reach the game list';
    rows.push(['Server Browser', ...(({
      listed: ['Listed', 'good'],
      not_hosting: ['Not yet: no game is up on the internet', 'maybe'],
      private: ['Not listed: it\'s set to unlisted', ''],
      off: ['Not listed (network.list_hosted_games is off)', ''],
      no_list: ['Not listed (no game list in network.browser_url)', ''],
      waiting: ['Being listed...', ''],
      failed: ['Not listed: ' + failed, 'no'],
    })[reach.listing] || [reach.listing, ''])]);
    rows.push(['Announced as', 'OpenCE network ' + status.network_version + (status.following ? ' (' + status.following + ')' : ''), '']);
    rows.push(['Players', status.players + ' of ' + status.maximum_players, '']);
    return rows;
  }

  // the verdict: [text, kind, help lines]
  function joinVerdict(status) {
    const reach = status.reach;
    const forward = reach.port_fixed
      ? 'Forward UDP ' + reach.port + ' to this machine on your router, or open it in your cloud provider\'s firewall.'
      : 'Give the server a fixed port first (HALO_NET_TUNNEL_PORT=2302, or network.tunnel_port in config.toml). Then forward that UDP port on your router, or open it in your cloud provider\'s firewall.';
    if (!reach.internet) {
      return ['Only players on your local network can join. Internet play is off.', 'no',
        ['Turn it on with network.online = true in config.toml (or HALO_NET_ONLINE=1), then restart the server.']];
    }
    if (reach.nat === 'strict' && reach.upnp !== 'forwarded') {
      return ['Some players can\'t. Your network is strict and the port isn\'t forwarded.', 'no', [forward,
        'On a home connection, turning on UPnP in the router also works.']];
    }
    if (reach.nat === 'unknown') {
      return ['Can\'t tell. The server got no answer from the internet.', 'maybe', [
        'Check that this machine can reach the internet over UDP. Some hosts and firewalls block it.',
        'With Docker, publish the UDP port too (ports: in docker-compose.yml).', forward]];
    }
    if (reach.nat === 'checking') return ['Checking your network...', 'maybe', []];
    if (reach.listing === 'not_hosting') {
      return ['Not yet. No game is up on the internet. This usually takes a few seconds after the server starts.', 'maybe', []];
    }
    const listed = reach.listing === 'listed';
    const text = listed ? 'Yes. Players can find it in the Server Browser and join.' :
      'Yes, with an invite link. It isn\'t in the Server Browser right now.';
    const help = [];
    if (reach.listing === 'private') help.push('To list it, turn on Listed in Settings, then restart the server.');
    if (reach.listing === 'failed') help.push('The server tries again by itself. The log has the game list\'s answer.');
    if (reach.upnp !== 'forwarded' && reach.port_fixed) {
      help.push('If friends still can\'t get in: ' + forward.charAt(0).toLowerCase() + forward.slice(1));
    }
    return [text, listed ? 'good' : 'maybe', help];
  }

  function showJoin(status) {
    const box = $('join');
    // (a server from before the reach fields: no card)
    if (!status.reach) {
      box.hidden = true;
      return;
    }
    box.hidden = false;
    const [text, kind, help] = joinVerdict(status);
    const verdict = $('join-verdict');
    verdict.textContent = text;
    verdict.className = 'join-verdict' + (kind === 'good' ? '' : ' ' + kind);
    const facts = $('join-facts');
    facts.replaceChildren();
    joinFacts(status).forEach(([name, value, tone]) => {
      facts.append(element('dt', name), element('dd', value, tone || undefined));
    });
    const helpBox = $('join-help');
    helpBox.replaceChildren();
    help.forEach((line) => helpBox.append(element('p', line)));
    if (kind !== 'good') {
      const more = element('p');
      const link = element('a', 'Ports and firewalls, step by step');
      link.href = HOST_GUIDE;
      link.target = '_blank';
      link.rel = 'noopener';
      more.append(link);
      helpBox.append(more);
    }
    helpBox.hidden = !helpBox.childNodes.length;
  }

  // ---------- players

  async function loadPlayers(background) {
    // (what the server refused of each player's machine this game: a
    // moderator's evidence, never a verdict; by player number)
    const moderator = can(0x002);
    const [data, evidence] = await Promise.all([api('/v1/players', { background: background }),
      moderator ? api('/v1/evidence', { background: background }).catch(() => null) : null]);
    const refused = {};
    if (evidence && evidence.players) evidence.players.forEach((entry) => { refused[entry.number] = entry; });
    const body = $('players-body');
    $('say-form').hidden = !moderator;
    $('evidence-head').hidden = !moderator;
    $('players-count').textContent = data.count + ' of ' + data.maximum_players;
    body.replaceChildren();
    if (!data.players.length) {
      const row = element('tr');
      const cell = element('td', 'No players', 'empty');
      cell.colSpan = moderator ? 9 : 8;
      row.append(cell);
      body.append(row);
      return;
    }
    data.players.forEach((player) => {
      const row = element('tr');
      const team = element('td', player.team || '-', player.team ? 'team-' + player.team : '');
      const actions = element('td', null, 'actions');
      if (can(0x002)) actions.append(button('Warn', 'small', () => warn(player)));
      if (can(0x002) && player.chat) {
        actions.append(player.chat === 'muted' ? button('Unmute chat', 'small', () => mute(player, false)) :
          button('Mute chat', 'small', () => mute(player, true)));
      }
      // (a team game: to the other team, as changing teams does)
      if (can(0x004) && (player.team === 'red' || player.team === 'blue')) {
        const other = player.team === 'red' ? 'blue' : 'red';
        actions.append(button(other === 'red' ? 'To Red' : 'To Blue', 'small', () => moveTeam(player, other)));
      }
      if (can(0x004)) actions.append(button('Kick', 'small', () => kick(player)));
      if (can(0x008)) actions.append(button('Ban', 'small danger', () => ban(player)));
      if (can(0x010)) actions.append(button('History', 'small', () => showHistory(String(player.number))));
      if (can(0x100)) actions.append(button('Make OP', 'small', () => makeOp(player)));
      row.append(
        element('td', player.number, 'num'),
        element('td', player.name),
        profileCell(player),
        team,
        element('td', player.score === null ? '-' : player.score, 'num'),
        element('td', player.ping === null ? '-' : player.ping, 'num'),
        element('td', player.role && player.role !== 'none' ? player.role : player.moderator_key ? 'key proved' : '-'),
      );
      if (moderator) row.append(evidenceCell(refused[player.number]));
      row.append(actions);
      body.append(row);
    });
  }

  // the Delta profile a player's game proved (verified, so never just a
  // name they typed), and the device they play on
  const DEVICES = { pc_windows: 'Windows', pc_macos: 'Mac', pc_linux: 'Linux', pc_freebsd: 'FreeBSD',
    android: 'Android', steam_deck: 'Steam Deck', ios: 'iPhone', xbox: 'Xbox', xbox360: 'Xbox 360',
    wiiu: 'Wii U', switch: 'Switch', xbox_uwp: 'Xbox Series' };
  function profileCell(player) {
    if (player.profile === null || player.profile === undefined) return element('td', '-');
    const device = DEVICES[player.device] || player.device || '';
    const cell = element('td', player.profile ? '@' + player.profile : 'No profile');
    if (device) cell.append(element('span', ' ' + device, 'muted'));
    return cell;
  }

  // a player's refusals: the total, and each kind it has any of
  function evidenceCell(entry) {
    if (!entry || !entry.total) return element('td', entry ? '0' : '-', 'num');
    const parts = Object.keys(entry.evidence).filter((kind) => entry.evidence[kind])
      .map((kind) => kind.replace(/_/g, ' ') + ' ' + entry.evidence[kind]);
    return element('td', entry.total + ': ' + parts.join(', '));
  }

  // the player still at that number, by name (they may have left, and
  // someone else joined, since the list was shown)
  async function stillThere(player) {
    const data = await api('/v1/players');
    const now = data.players.find((other) => other.number === player.number);
    if (!now || now.name !== player.name) {
      show(player.name + ' is no longer player ' + player.number + ': nothing was done', true);
      loadPlayers(false).catch(failed);
      return false;
    }
    return true;
  }

  async function warn(player) {
    const answer = await confirmAction('Warn ' + player.name + '? Their game shows the reason, if it is a Chupathingy game.', 'Warn', false, true);
    if (!answer || !answer.reason) return;
    try {
      if (!(await stillThere(player))) return;
      await command('sv_warn ' + player.number + ' ' + quote(answer.reason));
    } catch (error) {
      failed(error);
    }
  }

  // text chat: a muted player's lines are not passed on until they leave
  // (or are unmuted); their game is told
  async function mute(player, on) {
    const answer = await confirmAction(on ? 'Mute ' + player.name + "'s chat? Their lines are not passed on until they leave; their game is told." :
      'Unmute ' + player.name + "'s chat?", on ? 'Mute' : 'Unmute', false, false);
    if (!answer) return;
    try {
      if (!(await stillThere(player))) return;
      await command((on ? 'sv_mute ' : 'sv_unmute ') + player.number);
      await loadPlayers(false);
    } catch (error) {
      failed(error);
    }
  }

  // a team game: the player to the other team; they respawn on it at once
  async function moveTeam(player, team) {
    const answer = await confirmAction('Move ' + player.name + ' to the ' + team + ' team? They respawn on it, with no penalty.',
      'Move', false, false);
    if (!answer) return;
    try {
      if (!(await stillThere(player))) return;
      await command('sv_team ' + player.number + ' ' + team);
      await loadPlayers(false);
    } catch (error) {
      failed(error);
    }
  }

  // an OP moderates from the chat (sv_op): the answer says their code, once
  async function makeOp(player) {
    const answer = await confirmAction('Make ' + player.name + ' an OP? Their chat can then kick, ban and mute as a moderator. ' +
      'Their code shows here once: give it to them.', 'Make OP', false, false);
    if (!answer) return;
    try {
      if (!(await stillThere(player))) return;
      await command('sv_op ' + player.number);
    } catch (error) {
      failed(error);
    }
  }

  async function kick(player) {
    const answer = await confirmAction('Kick ' + player.name + '? Everyone on their machine is dropped; they may join again.', 'Kick', false, true);
    if (!answer) return;
    try {
      if (!(await stillThere(player))) return;
      await command('sv_kick ' + player.number + (answer.reason ? ' ' + quote(answer.reason) : ''));
      await loadPlayers(false);
    } catch (error) {
      failed(error);
    }
  }

  // whether the server reads a shared bans file (sv_banlist's file_on), asked
  // once a session
  let fileBansOn = null;

  async function ban(player) {
    if (fileBansOn === null && can(0x010)) {
      try {
        fileBansOn = !!(await api('/v1/bans')).file_on;
      } catch (error) {
        fileBansOn = false;
      }
    }
    const answer = await confirmAction('Ban ' + player.name + '? Their machine is dropped and kept out.', 'Ban', true, true,
      can(0x010) && fileBansOn);
    if (!answer) return;
    try {
      if (!(await stillThere(player))) return;
      await command((answer.shared ? 'sv_ban_shared ' : 'sv_ban ') + player.number + ' ' + answer.duration +
        (answer.reason ? ' ' + quote(answer.reason) : ''));
      await loadPlayers(false);
    } catch (error) {
      failed(error);
    }
  }

  // ---------- maps

  // an Xbox map pack's map as its pack names it ("wizard@cex: Gothra (CE+)",
  // from /v1/maps's map_packs; a server before map packs sends none)
  function mapLabel(name) {
    const pack = maps && maps.map_packs && maps.map_packs[name];
    return pack ? `${name}: ${pack.name} (${pack.tag})` : name;
  }

  function option(value, text) {
    const node = element('option', text === undefined ? value : text);
    node.value = value;
    return node;
  }

  async function loadMaps() {
    // (the map's controls only for a role that may change it, as in the game)
    $('map-controls').hidden = !can(0x040);
    $('maps-readonly').hidden = can(0x040);
    const [cycle, status, types] = await Promise.all([api('/v1/mapcycle'), api('/v1/status'), api('/v1/gametypes')]);
    if (!maps) {
      maps = await api('/v1/maps');
      $('map-select').replaceChildren(...maps.maps.map((name) => option(name, mapLabel(name))));
    }
    // (the built-ins and the server's own game type files, which change
    // while the page is open)
    const names = (types.gametypes || []).filter((type) => !type.problem).concat(types.builtins || []).map((type) => type.name);
    if (names.join(' ') !== typeNames) {
      typeNames = names.join(' ');
      $('type-select').replaceChildren(...typeOptions(types));
    }
    if (maps.maps.includes(status.map)) $('map-select').value = status.map;
    if (names.includes(status.game_type)) $('type-select').value = status.game_type;
    $('playlist-name').textContent = cycle.playlist;
    const body = $('playlist-body');
    body.replaceChildren();
    cycle.entries.forEach((entry) => {
      const row = element('tr', null, entry.number === cycle.entry ? 'current' : '');
      let mark = '';
      if (entry.number === cycle.entry) {
        mark = cycle.chosen ? 'next' : cycle.state === 'lobby' ? 'in the lobby' : 'playing';
      }
      row.append(element('td', entry.number, 'num'), element('td', entry.map), element('td', entry.game_type), element('td', mark));
      body.append(row);
    });
    const extra = [];
    if (cycle.chosen) extra.push('Now: ' + cycle.chosen.game_type + ' on ' + cycle.chosen.map + ' (chosen by a command).');
    if (cycle.next) extra.push('Next: ' + cycle.next.game_type + ' on ' + cycle.next.map + ' (chosen by a command), then the playlist.');
    $('playlist-extra').textContent = extra.join(' ');
  }

  async function playMap(event) {
    event.preventDefault();
    const map = $('map-select').value;
    const type = $('type-select').value;
    if (!map || !type) return;
    if (!(await confirmAction('Play ' + type + ' on ' + map + ' now? A game in progress ends at once.', 'Play'))) return;
    try {
      await command('sv_map ' + quote(map) + ' ' + quote(type));
      await loadMaps();
    } catch (error) {
      failed(error);
    }
  }

  async function skip() {
    if (!(await confirmAction('Next map now? A game in progress ends at once, and the playlist\'s next entry starts.', 'Next map'))) return;
    try {
      await command('sv_mapcycle_next');
      await loadMaps();
    } catch (error) {
      failed(error);
    }
  }

  async function endGame() {
    if (!(await confirmAction('End the game in progress? Its carnage report shows, then the next entry.', 'End game'))) return;
    try {
      await command('sv_end_game');
      await loadMaps();
    } catch (error) {
      failed(error);
    }
  }

  // ---------- bans

  async function loadBans() {
    const data = await api('/v1/bans');
    const body = $('bans-body');
    $('bans-count').textContent = String(data.count);
    body.replaceChildren();
    loadShared(data);
    loadFileBans(data);
    if (!data.bans.length) {
      const row = element('tr');
      const cell = element('td', 'No bans', 'empty');
      cell.colSpan = 6;
      row.append(cell);
      body.append(row);
      return;
    }
    data.bans.forEach((entry) => {
      const row = element('tr');
      const actions = element('td', null, 'actions');
      if (can(0x020)) actions.append(button('Unban', 'small', () => unban(entry)));
      row.append(
        element('td', entry.number, 'num'),
        element('td', entry.when || '-'),
        element('td', entry.players || '-'),
        element('td', entry.until === null ? 'forever' : duration(entry.seconds_left)),
        element('td', entry.reason || '-'),
        actions,
      );
      body.append(row);
    });
  }

  // the shared bans file's (sv_banlist's "file": G and 8 hex digits each)
  function loadFileBans(data) {
    fileBansOn = !!data.file_on;
    $('file-bans').hidden = !data.file_on;
    const body = $('file-body');
    const entries = data.file || [];
    $('file-count').textContent = String(data.file_count || 0);
    body.replaceChildren();
    if (!entries.length) {
      const row = element('tr');
      const cell = element('td', 'No bans in the file', 'empty');
      cell.colSpan = 6;
      row.append(cell);
      body.append(row);
    }
    const now = Date.now() / 1000;
    entries.forEach((entry) => {
      const row = element('tr');
      const actions = element('td', null, 'actions');
      if (can(0x020)) {
        actions.append(button('Unban', 'small', async () => {
          if (!(await confirmAction('Lift ' + entry.number + ' (' + (entry.players || '-') + ') on every server sharing the file?',
            'Unban'))) return;
          try {
            await command('sv_unban ' + entry.number);
            await loadBans();
          } catch (error) {
            failed(error);
          }
        }));
      }
      row.append(
        element('td', entry.number, 'num'),
        element('td', entry.server || 'by hand'),
        element('td', entry.players || '-'),
        element('td', entry.until === null ? 'forever' : duration(Math.max(0, entry.until - now))),
        element('td', entry.reason || '-'),
        actions,
      );
      body.append(row);
    });
  }

  function loadShared(data) {
    const body = $('shared-body');
    const shared = data.shared || [];
    $('shared-count').textContent = String(shared.length);
    body.replaceChildren();
    if (!shared.length) {
      const row = element('tr');
      const cell = element('td', 'No shared bans', 'empty');
      cell.colSpan = 7;
      row.append(cell);
      body.append(row);
    }
    const now = Date.now() / 1000;
    shared.forEach((entry) => {
      const row = element('tr', null, entry.excepted ? 'closed' : '');
      const actions = element('td', null, 'actions');
      if (entry.excepted) actions.append(element('span', 'Let in here', 'hint'));
      else if (can(0x020)) actions.append(button('Unban here', 'small', () => unbanShared(entry)));
      row.append(
        element('td', entry.number, 'num'),
        element('td', entry.list || '-'),
        element('td', entry.source || '-'),
        element('td', entry.players || '-'),
        element('td', entry.until === null ? 'forever' : duration(Math.max(0, entry.until - now))),
        element('td', entry.reason || '-'),
        actions,
      );
      body.append(row);
    });
    api('/v1/ban_lists').then((lists) => {
      const names = lists.lists.map((list) => list.name + ' (' + list.entries + ')').join(', ');
      $('shared-state').textContent = 'Sharing this server\'s bans: ' + (lists.sharing ? 'on' : 'off') + '. ' +
        (names ? 'Lists: ' + names + '.' : 'No lists taken.');
    }).catch(() => { $('shared-state').textContent = ''; });
  }

  async function unbanShared(entry) {
    if (!(await confirmAction('Let ' + (entry.players || 'this player') + ' in on this server? The list keeps the ban.', 'Unban here'))) return;
    try {
      await command('sv_unban ' + entry.number);
      await loadBans();
    } catch (error) {
      failed(error);
    }
  }

  async function unban(entry) {
    if (!(await confirmAction('Lift the ban on ' + (entry.players || 'ban ' + entry.number) + '?', 'Unban'))) return;
    try {
      // (the ban still that number: another may have been lifted since)
      const data = await api('/v1/bans');
      const now = data.bans.find((other) => other.number === entry.number);
      if (!now || now.when !== entry.when || now.id !== entry.id || now.players !== entry.players) {
        show('The bans changed since they were shown: nothing was done', true);
        await loadBans();
        return;
      }
      await command('sv_unban ' + entry.number);
      await loadBans();
    } catch (error) {
      failed(error);
    }
  }

  // ---------- join history (sv_history)

  let historyAsked = '';

  function showHistory(text) {
    $('history-query').value = text;
    historyAsked = text;
    select('history');
  }

  function historyTime(seconds) {
    return new Date(seconds * 1000).toLocaleString();
  }

  async function loadHistory() {
    const results = $('history-results');
    if (!historyAsked) {
      $('history-count').textContent = '';
      $('history-state').textContent = '';
      results.replaceChildren();
      return;
    }
    let data;
    try {
      data = await query('sv_history ' + quote(historyAsked));
    } catch (error) {
      results.replaceChildren();
      $('history-count').textContent = '';
      $('history-state').textContent = error.message;
      return;
    }
    $('history-count').textContent = String(data.count);
    $('history-state').textContent = data.count ? historyAsked + ': ' + data.count + (data.count === 1 ? ' machine' : ' machines') +
      ' in the last ' + data.days + ' days, newest first' + (data.count > data.machines.length ? ' (' + data.machines.length + ' shown)' : '') + '.' :
      'No joins of ' + historyAsked + ' in the last ' + data.days + ' days.';
    results.replaceChildren(...data.machines.map((machine, index) => {
      const block = element('div', null, 'history-machine');
      const heading = element('h3', 'Machine ' + (index + 1));
      const facts = element('p', 'Hardware id ' + (machine.hwid || 'none') + ', address ' + machine.address +
        (machine.addresses > 1 ? ' (and ' + (machine.addresses - 1) + ' before)' : '') + ', ' + machine.joins +
        (machine.joins === 1 ? ' join, ' : ' joins, ') + historyTime(machine.first) + ' to ' + historyTime(machine.last) + '.', 'hint');
      const address = button('Same address', 'small', () => showHistory(machine.address));
      const table = element('table');
      const head = element('thead');
      const headRow = element('tr');
      ['Name', 'Client', 'Joins', 'Last', 'Version', ''].forEach((text) => headRow.append(element('th', text)));
      head.append(headRow);
      const body = element('tbody');
      machine.names.forEach((used) => {
        const row = element('tr');
        const client = used.client === 'delta' ? (used.handle ? 'Delta, verified as ' + used.handle : 'Delta') :
          used.client === 'legacy' ? 'Legacy' : used.client === 'ce' ? 'Custom Edition' : used.client;
        const actions = element('td', null, 'actions');
        actions.append(button('Look up', 'small', () => showHistory(used.name)));
        row.append(element('td', used.name), element('td', client), element('td', used.joins, 'num'),
          element('td', historyTime(used.last)), element('td', used.version || '-'), actions);
        body.append(row);
      });
      table.append(head, body);
      const wrap = element('div', null, 'table-wrap');
      wrap.append(table);
      block.append(heading, facts, address, wrap);
      if (machine.more_names) block.append(element('p', 'More names than shown.', 'hint'));
      return block;
    }));
  }

  // ---------- log

  async function loadLog(background) {
    const data = await api('/v1/log?since=' + logNext, { background: background });
    const pre = $('log-lines');
    if (data.next < logNext) {
      // (the server restarted: its lines begin again)
      pre.replaceChildren();
    }
    if (data.missed && logNext) pre.append(element('span', '... (lines missed)\n'));
    // (a node a line, so that LOG_KEEP counts lines)
    pre.append(...data.lines.map((line) => {
      const when = new Date(line.time * 1000);
      return document.createTextNode(when.toLocaleTimeString([], { hour12: false }) + '  ' + line.text + '\n');
    }));
    while (pre.childNodes.length > LOG_KEEP) pre.removeChild(pre.firstChild);
    logNext = data.next;
    if ($('log-follow').checked) pre.scrollTop = pre.scrollHeight;
    if (data.lines.length >= 500) setTimeout(() => refresh(true), 0);
  }

  // a command typed in the Log tab, its output below it (the server checks
  // the role, as it does every command)
  async function runCommand(event) {
    event.preventDefault();
    const line = $('command-line').value.trim();
    if (!line) return;
    const output = $('command-output');
    try {
      const result = await api('/v1/command', { body: { command: line } });
      output.textContent = '> ' + line + '\n' + (result.output.trim() || (result.ok ? 'done' : 'failed'));
      output.classList.toggle('bad', !result.ok);
      output.hidden = false;
      if (result.ok) $('command-line').value = '';
    } catch (error) {
      failed(error);
    }
  }

  // ---------- settings

  let settingsShown = [];
  const SOURCES = { file: 'saved', environment: 'the environment', default: 'default' };

  async function loadSettings(background) {
    // (while linking, only the link's state, every few seconds)
    if (background) return showLink(await api('/v1/link', { background: true }));
    const [settings, link] = await Promise.all([api('/v1/settings'), api('/v1/link')]);
    showLink(link);
    settingsShown = settings.settings || [];
    const find = (key) => settingsShown.find((entry) => entry.key === key) || {};
    const name = find('name');
    const most = find('maximum_players');
    $('name-input').value = name.value || '';
    $('max-input').value = most.value || '';
    if (most.maximum) $('max-input').max = most.maximum;
    // (one place for the name and the most players: saved like any setting,
    // and sv_name, sv_maxplayers and the site save them too; a value set in
    // the environment wins at start, so a change then lasts until a restart)
    const fixed = [name, most].filter((entry) => entry.environment);
    $('name-source').textContent = fixed.length
      ? fixed.map((entry) => entry.label).join(' and ') + ': set in the server\'s environment (' +
        fixed.map((entry) => entry.environment_variable).join(', ') + '), which wins when it starts, so a change here lasts until a restart. ' +
        'Change the environment to keep it.'
      : 'Saved in admin/settings.toml, the same as sv_name and sv_maxplayers on the console; from the next lobby (now, in the lobby).';
    const body = $('settings-body');
    body.replaceChildren();
    settingsShown.forEach((entry) => {
      const row = element('tr');
      row.append(element('td', entry.label || entry.key), element('td', entry.value === null ? '-' : entry.value),
        element('td', SOURCES[entry.source] || entry.source || '-'));
      body.append(row);
    });
    // (the rest, by their labels; the name and the most players are above)
    const others = settingsShown.filter((entry) => !['name', 'maximum_players', 'playlist', 'playlist_environment'].includes(entry.key));
    $('set-key').replaceChildren(...others.map((entry) => {
      const node = option(entry.key, (entry.label || entry.key) + (entry.environment ? ' (set in the environment)' : ''));
      node.disabled = !!entry.environment;
      return node;
    }));
    const first = others.find((entry) => !entry.environment);
    if (first) $('set-key').value = first.key;
    settingKind();
    const editable = can(0x080);
    ['set-form', 'name-form'].forEach((id) => { $(id).hidden = !editable; });
  }

  // the value's field for the setting picked: yes/no, or a number in range
  function settingKind() {
    const entry = settingsShown.find((other) => other.key === $('set-key').value) || {};
    const choice = entry.kind === 'boolean';
    $('set-choice').hidden = !choice;
    $('set-value').hidden = choice;
    $('set-value').required = !choice;
    $('set-value').type = entry.kind === 'integer' ? 'number' : 'text';
    if (entry.kind === 'integer') {
      $('set-value').min = entry.minimum;
      $('set-value').max = entry.maximum;
    } else {
      $('set-value').removeAttribute('min');
      $('set-value').removeAttribute('max');
    }
    if (choice) $('set-choice').value = entry.value === 'true' ? 'true' : 'false';
  }

  function showLink(link) {
    const before = linkState;
    linkState = link.enabled ? link.state : 'off';
    // (the server says which page; an older server's answer has no page)
    const url = link.code ? (link.page || link.site + '/servers/link?code=' + encodeURIComponent(link.code)) : '';
    const states = {
      off: 'Not linked. Linking lets you manage this server, and give people roles here, from your profile on the Chupathingy site.',
      linking: link.code ? 'Linking: the code is ' + link.code + '.' : 'Linking: the owner is finishing it on the site.',
      linked: 'Linked to ' + link.owner + '\'s account (site roles at most ' + link.role_cap + ').',
    };
    $('link-state').textContent = link.enabled ? (states[link.state] || '') + (link.problem ? ' ' + link.problem : '')
      : 'The link to the Chupathingy site is off on this server (HALO_DEDICATED_LINK).';
    $('link-code').hidden = !link.enabled || link.state !== 'linking';
    $('link-url').textContent = url || '...';
    if (url) $('link-url').href = url;
    else $('link-url').removeAttribute('href');
    $('link-copy').disabled = !url;
    $('link-wait').textContent = url ? 'This page shows "Linked" by itself once the site has the code.' : '';
    $('link-buttons').hidden = !link.enabled || !can(0x100);
    $('link-start').hidden = link.state !== 'off';
    $('link-stop').hidden = link.state === 'off';
    $('link-stop').textContent = link.state === 'linking' ? 'Stop linking' : 'Unlink';
    if (before === 'linking' && linkState === 'linked') show('Linked to ' + link.owner + '\'s account.');
    showBadge(link.badge || { state: 'off' });
  }

  // the server badge (docs/server-badges.md): what this server's
  // server_badge.cert is, while it's linked
  const BADGE_TIERS = { official: 'Official server', developer: 'Developer server', community: 'Community server' };
  function showBadge(badge) {
    const day = badge.expires ? new Date(badge.expires * 1000).toLocaleDateString() : '';
    const states = {
      none: 'None',
      checking: 'Checking',
      unreadable: 'server_badge.cert is not a certificate',
      other_server: 'For another link key. Ask for a new one on the site.',
      not_signed: 'Not signed by a badge key this build knows',
      unknown_tier: 'A kind this build doesn\'t know',
      expired: 'Expired ' + day + '. Ask for a new one on the site.',
      not_yet: 'Not valid yet',
      good: (BADGE_TIERS[badge.tier] || badge.tier) + (badge.label ? ' (' + badge.label + ')' : '') +
        (day ? ', until ' + day : ''),
    };
    $('link-badge').hidden = badge.state === 'off' || !states[badge.state];
    $('link-badge').textContent = 'Server badge: ' + (states[badge.state] || '');
  }

  async function copyLink() {
    const url = $('link-url').href;
    try {
      await navigator.clipboard.writeText(url);
      show('The link is copied.');
    } catch (error) {
      // (no clipboard: a page over plain HTTP, or an older browser)
      const range = document.createRange();
      range.selectNodeContents($('link-url'));
      getSelection().removeAllRanges();
      getSelection().addRange(range);
      show('Copy the selected link (Ctrl+C, or Cmd+C on a Mac).');
    }
  }

  async function saveSetting(event) {
    event.preventDefault();
    const entry = settingsShown.find((other) => other.key === $('set-key').value) || {};
    const value = entry.kind === 'boolean' ? $('set-choice').value : $('set-value').value;
    try {
      await command('sv_set ' + $('set-key').value + ' ' + quote(value));
      $('set-value').value = '';
      await loadSettings();
    } catch (error) {
      failed(error);
    }
  }

  async function linkStart() {
    if (!(await confirmAction('Link this server to your account on the Chupathingy site? This page shows a link to open there, signed in.', 'Link'))) return;
    try {
      await command('sv_link');
      linkState = 'linking';
      await refresh(false);
    } catch (error) {
      failed(error);
    }
  }

  async function linkStop() {
    if (linkState === 'linking') {
      try {
        await command('sv_unlink');
        await loadSettings();
      } catch (error) {
        failed(error);
      }
      return;
    }
    if (!(await confirmAction('Unlink this server from the Chupathingy site? Its credential is deleted at once.', 'Unlink'))) return;
    try {
      await command('sv_unlink');
      await loadSettings();
    } catch (error) {
      failed(error);
    }
  }

  // ---------- playlists and game types

  let editing = '';
  let editingType = '';

  async function query(line) {
    return api('/v1/query', { body: { command: line } });
  }

  async function loadPlaylists() {
    const [lists, types] = await Promise.all([api('/v1/playlists'), api('/v1/gametypes')]);
    if (!maps) maps = await api('/v1/maps');
    const body = $('playlists-body');
    body.replaceChildren();
    $('playlist-new-from').replaceChildren(option('', '(empty)'), ...lists.playlists.map((list) => option(list.name)));
    lists.playlists.forEach((list) => {
      const row = element('tr', null, list.active ? 'current' : '');
      const actions = element('td', null, 'actions');
      actions.append(button('Open', 'small', () => openPlaylist(list.name)));
      row.append(element('td', list.name + (list.active ? ' (playing)' : list.next ? ' (next)' : '')),
        element('td', list.entries, 'num'), element('td', list.path), actions);
      body.append(row);
    });
    $('editor-map').replaceChildren(...maps.maps.map((name) => option(name, mapLabel(name))));
    $('editor-type').replaceChildren(...typeOptions(types));
    if (editing) await openPlaylist(editing);
  }

  async function openPlaylist(name) {
    const list = await query('sv_playlist ' + name);
    editing = name;
    $('playlist-editor').hidden = false;
    $('editor-name').textContent = list.name + (list.editable ? '' : ' (the server\'s own: a change is saved as a copy)');
    const body = $('editor-body');
    body.replaceChildren();
    list.entries.forEach((entry) => {
      const row = element('tr');
      const actions = element('td', null, 'actions');
      if (entry.number > 1) actions.append(button('Up', 'small', () => playlistCommand('sv_playlist_move ' + name + ' ' + entry.number + ' ' + (entry.number - 1))));
      actions.append(button('Remove', 'small', () => playlistCommand('sv_playlist_remove ' + name + ' ' + entry.number)));
      row.append(element('td', entry.number, 'num'), element('td', entry.map), element('td', entry.game_type + (entry.problem ? ' (' + entry.problem + ')' : '')), actions);
      body.append(row);
    });
  }

  async function playlistCommand(line) {
    try {
      await command(line);
      await loadPlaylists();
    } catch (error) {
      failed(error);
    }
  }

  // ---------- game types

  // the game types a playlist or Play now can name: the server's own files
  // first (those that read right), then the built-ins
  function typeOptions(types) {
    const yours = (types.gametypes || []).filter((type) => !type.problem);
    const builtins = (types.builtins || []).map((type) => option(type.name));
    if (!yours.length) return builtins;
    const mine = element('optgroup');
    mine.label = 'Yours';
    mine.append(...yours.map((type) => option(type.name, type.title ? type.name + ' (' + type.title + ')' : type.name)));
    const rest = element('optgroup');
    rest.label = 'Built in';
    rest.append(...builtins);
    return [mine, rest];
  }

  // a setting's group, by the table its key is in (a game type file's)
  const TYPE_GROUPS = {
    '': 'Game', players: 'Players', items: 'Weapons and items', indicators: 'Indicators', team_play: 'Team play',
    vehicles: 'Vehicles', slayer: 'Slayer', ctf: 'Capture the Flag', king: 'King of the Hill', oddball: 'Oddball',
    race: 'Race', bomb: 'Bomb',
  };

  function typeWords(text) {
    const words = String(text).replace(/_/g, ' ');
    return words.charAt(0).toUpperCase() + words.slice(1);
  }

  // a name a game type file may have, from a file's or a title's
  function typeFileName(text) {
    const name = String(text).replace(/\.toml$/i, '').toLowerCase().replace(/[^a-z0-9_-]+/g, '_').replace(/^[_-]+|_+$/g, '').slice(0, 31);
    return name || 'gametype';
  }

  let gametypes = null;

  async function loadGametypes() {
    const types = await api('/v1/gametypes');
    const write = can(0x080);
    gametypes = types;
    const files = types.gametypes || [];
    const builtins = types.builtins || [];
    $('gametypes-count').textContent = files.length || '';
    const body = $('gametypes-body');
    body.replaceChildren();
    files.forEach((type) => {
      const row = element('tr', null, type.name === editingType ? 'current' : '');
      const actions = element('td', null, 'actions');
      if (!type.problem) actions.append(button(write ? 'Edit' : 'Open', 'small', () => openGametype(type.name)));
      if (write) actions.append(button('Delete', 'small', () => deleteGametype(type.name)));
      if (type.problem) {
        const problem = element('td', type.problem, 'bad-text');
        problem.colSpan = 2;
        row.append(element('td', type.name, 'mono'), problem, actions);
      } else {
        row.append(element('td', type.name, 'mono'), element('td', type.title || ''), element('td', type.base), actions);
      }
      body.append(row);
    });
    if (!files.length) {
      const empty = element('td', 'None yet', 'empty');
      empty.colSpan = 4;
      const row = element('tr');
      row.append(empty);
      body.append(row);
    }
    const base = $('gametype-new-base').value;
    $('gametype-new-base').replaceChildren(...typeOptions(types));
    if (base) $('gametype-new-base').value = base;
    $('gametype-new-form').hidden = !write;
    $('builtins-count').textContent = builtins.length || '';
    const builtinsBody = $('builtins-body');
    builtinsBody.replaceChildren();
    builtins.forEach((type) => {
      const row = element('tr', null, type.name === editingType ? 'current' : '');
      const actions = element('td', null, 'actions');
      actions.append(button('Open', 'small', () => openGametype(type.name)));
      if (write) actions.append(button('Copy', 'small', () => copyGametype(type.name)));
      row.append(element('td', type.name, 'mono'), element('td', TYPE_GROUPS[type.engine] || typeWords(type.engine)), actions);
      builtinsBody.append(row);
    });
    if (editingType) await showGametype(editingType);
  }

  async function openGametype(name) {
    editingType = name;
    try {
      await loadGametypes();
      $('gametype-editor').scrollIntoView({ block: 'nearest' });
    } catch (error) {
      failed(error);
    }
  }

  // a new game type starts from this one: its name is the host's to give
  function copyGametype(name) {
    $('gametype-new-base').value = name;
    $('gametype-new-name').focus();
  }

  // a setting's control: a checkbox, a select of its choices or a number in
  // its range, set as the game type's value; a change saves it at once
  function typeControl(field, value, fileSets, editable) {
    const label = element('label', null, field.kind === 'boolean' ? 'check type-field' : 'type-field');
    let control;
    if (field.kind === 'boolean') {
      control = element('input');
      control.type = 'checkbox';
      control.checked = value === true;
    } else if (field.kind === 'choice') {
      control = element('select');
      control.append(...field.choices.map((choice) => option(choice, typeWords(choice))));
      control.value = String(value);
    } else {
      control = element('input');
      if (field.kind === 'integer') {
        control.type = 'number';
        control.min = field.minimum;
        control.max = field.maximum;
      } else {
        control.maxLength = field.maximum;
      }
      control.value = String(value);
    }
    control.disabled = !editable;
    control.dataset.key = field.key;
    const text = element('span', field.label);
    // (a short unit beside the label; a longer note on hover, as a title)
    if (field.unit && field.unit.length <= 22 && !/custom/.test(field.unit)) text.append(element('span', ' (' + field.unit + ')', 'muted'));
    else if (field.unit) label.title = field.unit;
    if (field.kind === 'boolean') label.append(control, text);
    else label.append(text, control);
    if (fileSets) label.classList.add('changed');
    control.addEventListener('change', () => {
      if (field.kind !== 'boolean' && !control.reportValidity()) return;
      setGametype(field.key, field.kind === 'boolean' ? (control.checked ? 'true' : 'false') : control.value);
    });
    return label;
  }

  async function showGametype(name) {
    let type;
    try {
      type = await query('sv_gametype ' + name);
    } catch (error) {
      // (deleted meanwhile, or a file that no longer reads)
      editingType = '';
      $('gametype-editor').hidden = true;
      return;
    }
    const editable = can(0x080) && !type.builtin;
    const set = new Set(type.set || []);
    const values = type.values || {};
    $('gametype-editor').hidden = false;
    $('gametype-name').textContent = name + (type.builtin ? ' (built in)' : ', based on ' + type.base);
    const fields = $('gametype-fields');
    fields.replaceChildren();
    const groups = new Map();
    const group = (key) => {
      const table = key.includes('.') ? key.slice(0, key.indexOf('.')) : '';
      if (!groups.has(table)) {
        const block = element('div', null, 'type-group');
        block.append(element('h3', TYPE_GROUPS[table] || typeWords(table)), element('div', null, 'type-fields'));
        groups.set(table, block);
        fields.append(block);
      }
      return groups.get(table).lastChild;
    };
    (gametypes.fields || []).forEach((field) => {
      let value = values[field.key];
      if (field.key === 'base') return;
      if (field.key === 'name') {
        // (a built-in is named by the game)
        if (type.builtin) return;
        value = type.title || '';
      } else if (value === undefined) {
        return;
      }
      // (a side's vehicle counts and the starting weapons are read only when
      // their choice is "custom")
      const side = /^vehicles\.(red|blue)_/.exec(field.key);
      if (side && values['vehicles.' + side[1]] !== 'custom') return;
      if (/^items\.(primary|secondary)_weapon$/.test(field.key) && values['items.loadout'] !== 'custom') return;
      group(field.key).append(typeControl(field, value, set.has(field.key), editable));
    });
  }

  async function setGametype(key, value) {
    try {
      await command('sv_gametype_set ' + editingType + ' ' + key + ' ' + quote(value));
      await loadGametypes();
    } catch (error) {
      failed(error);
    }
  }

  async function gametypeCommand(line, open) {
    try {
      if (await command(line) && open) editingType = open;
      await loadGametypes();
    } catch (error) {
      failed(error);
    }
  }

  async function deleteGametype(name) {
    if (!(await confirmAction('Delete the game type ' + name + '?', 'Delete'))) return;
    if (editingType === name) {
      editingType = '';
      $('gametype-editor').hidden = true;
    }
    gametypeCommand('sv_gametype_delete ' + name);
  }

  // a game type file from the host's computer (one a game saved in its save
  // folder's gametypes/, or one written by hand): saved whole, under its
  // file's name, once the server has checked it
  async function importGametype() {
    const input = $('gametype-import-file');
    const file = input.files && input.files[0];
    input.value = '';
    if (!file) return;
    try {
      if (file.size > 16384) throw new Error(file.name + ' is too large for a game type file.');
      const text = await file.text();
      let name = typeFileName(file.name);
      if (((gametypes && gametypes.builtins) || []).some((type) => type.name === name)) name = (name + '_custom').slice(0, 31);
      if (((gametypes && gametypes.gametypes) || []).some((type) => type.name === name) &&
        !(await confirmAction('Replace the game type ' + name + ' with ' + file.name + '?', 'Replace'))) return;
      const result = await api('/v1/file', { body: { kind: 'gametype', name: name, text: text } });
      show(result.output.trim() || (result.ok ? 'done' : 'failed'), !result.ok);
      if (result.ok) editingType = name;
      await loadGametypes();
    } catch (error) {
      failed(error);
    }
  }

  // ---------- people

  async function loadPeople() {
    const data = await api('/v1/accounts');
    const owner = can(0x100);
    const body = $('accounts-body');
    body.replaceChildren();
    data.accounts.forEach((account) => {
      const row = element('tr');
      const actions = element('td', null, 'actions');
      if (owner && account.name !== session.name) {
        const role = element('select');
        ['moderator', 'admin', 'owner'].forEach((name) => role.append(option(name)));
        role.value = account.role;
        role.addEventListener('change', () => peopleCommand('/v1/accounts/role', { user: account.name, role: role.value }));
        actions.append(role,
          button('Reset', 'small', () => resetAccount(account)),
          button('Remove', 'small danger', () => removeAccount(account)));
      }
      row.append(element('td', account.name), element('td', account.role), element('td', account.totp ? 'on' : 'off'),
        element('td', account.key ? account.key.slice(0, 8) : '-'), actions);
      body.append(row);
    });
    const invites = $('invites-body');
    invites.replaceChildren();
    data.invites.forEach((entry) => {
      const row = element('tr');
      const actions = element('td', null, 'actions');
      actions.append(button('Revoke', 'small', () => peopleCommand('/v1/accounts/revoke', { id: entry.id })));
      row.append(element('td', entry.role), element('td', entry.account || 'a new account'), element('td', entry.made_by),
        element('td', duration(entry.seconds_left)), actions);
      invites.append(row);
    });
    $('invite-role').querySelectorAll('option').forEach((node) => {
      node.disabled = !owner && node.value !== 'moderator';
    });
    $('require-2fa').checked = data.require_2fa;
    $('require-label').hidden = !owner;
    const holders = $('holders-body');
    holders.replaceChildren();
    $('mod-add-form').hidden = !owner;
    $('people-players').hidden = !owner;
    if (owner) {
      const [list, players] = await Promise.all([api('/v1/moderators'), api('/v1/players')]);
      showHolders(list);
      showPeoplePlayers(players);
    }
  }

  // the players in the game, each given a role in one click once their game
  // has proved who they are (a moderator key, or a Delta profile)
  function showPeoplePlayers(data) {
    const body = $('people-players-body');
    body.replaceChildren();
    const players = data.players || [];
    $('people-players-count').textContent = String(players.length);
    if (!players.length) {
      const row = element('tr');
      const cell = element('td', 'Nobody is in the game.', 'empty');
      cell.colSpan = 5;
      row.append(cell);
      body.append(row);
      return;
    }
    players.forEach((player) => {
      const row = element('tr');
      const actions = element('td', null, 'actions');
      const role = player.role && player.role !== 'none' ? player.role : '';
      const signed = player.profile ? '@' + player.profile : player.moderator_key ? 'moderator key' : '';
      if (signed) {
        if (role !== 'admin' && role !== 'owner') actions.append(button('Make admin', 'small primary', () => giveRole(player, 'admin')));
        if (!role) actions.append(button('Make moderator', 'small', () => giveRole(player, 'moderator')));
      }
      row.append(element('td', player.number, 'num'), element('td', player.name), element('td', role || '-'),
        element('td', signed || 'not yet'), actions);
      body.append(row);
    });
  }

  async function giveRole(player, role) {
    try {
      if (!(await stillThere(player))) return;
      await peopleLine('sv_mod_add ' + player.number + ' ' + role);
    } catch (error) {
      failed(error);
    }
  }

  const FROM = { file: 'moderators.txt', account: 'panel account', site: 'site profile' };

  // everyone with a role here, from each place (sv_mod_list)
  function showHolders(list) {
    const holders = $('holders-body');
    const site = list.site || {};
    (list.holders || []).forEach((entry) => {
      const row = element('tr');
      const actions = element('td', null, 'actions');
      let detail = '-';
      let keyed = false;
      let role = entry.role;
      if (entry.source === 'file') {
        detail = entry.key.slice(0, 16) + '...';
        keyed = true;
        actions.append(button('Remove', 'small', () => peopleLine('sv_mod_remove ' + entry.key)));
      } else if (entry.source === 'account') {
        detail = entry.key ? entry.key.slice(0, 16) + '...' : 'not bound to a game (the panel only)';
        keyed = !!entry.key;
      } else if (entry.source === 'site') {
        detail = entry.keys + (entry.keys === 1 ? ' game' : ' games') + ' on the profile' + (entry.state === 'cached' ? ' (cached)' : '');
        if (entry.site_role !== entry.role) role += ' (the site says ' + entry.site_role + ')';
      }
      row.append(element('td', entry.name || '-'), element('td', role), element('td', FROM[entry.source] || entry.source),
        element('td', detail, keyed ? 'mono' : ''), actions);
      holders.append(row);
    });
    if (!(list.holders || []).length) {
      const row = element('tr');
      const cell = element('td', 'Nobody has a role here yet.', 'empty');
      cell.colSpan = 5;
      row.append(cell);
      holders.append(row);
    }
    $('holders-count').textContent = String((list.holders || []).length);
    const ago = site.heard_seconds_ago >= 0 ? duration(site.heard_seconds_ago) + ' ago' : 'not yet';
    const states = {
      none: 'Site roles: none (the server is not linked, or the site has given no roles here).',
      live: 'Site roles: live, at most ' + site.role_cap + ' (HALO_DEDICATED_LINK_ROLE); the site last answered ' + ago + '.',
      cached: 'Site roles: from the server\'s cache, at most ' + site.role_cap + '. The site has not answered since the server started (last ' + ago + '); they hold ' + site.expire_hours + ' hours without it.',
      expired: 'Site roles: dropped, the site has not answered for ' + site.expire_hours + ' hours (last ' + ago + '). They come back, with any change made there, when it answers.',
    };
    $('site-roles').textContent = states[site.state] || '';
  }

  async function addModerator(event) {
    event.preventDefault();
    const name = $('mod-add-name').value.trim();
    await peopleLine('sv_mod_add ' + $('mod-add-key').value.trim().toLowerCase() + ' ' + $('mod-add-role').value + (name ? ' ' + quote(name) : ''));
    $('mod-add-key').value = '';
    $('mod-add-name').value = '';
  }

  async function peopleCommand(path, body) {
    try {
      const data = await api(path, { body: body });
      show(data.message || 'done');
      await loadPeople();
      return data;
    } catch (error) {
      failed(error);
      return null;
    }
  }

  async function peopleLine(line) {
    try {
      await command(line);
      await loadPeople();
    } catch (error) {
      failed(error);
    }
  }

  function inviteLink(code) {
    return location.origin + '/#invite=' + code;
  }

  async function makeInvite(event) {
    event.preventDefault();
    const data = await peopleCommand('/v1/accounts/invite', { role: $('invite-role').value });
    if (!data) return;
    const notice = $('invite-link');
    notice.textContent = 'Send this link to the person, privately; it works once, for 48 hours: ' + inviteLink(data.code);
    notice.hidden = false;
  }

  async function resetAccount(account) {
    if (!(await confirmAction('Make a link for ' + account.name + ' to set a new password? Their second factor is turned off, and their sessions end when it is used.', 'Make the link'))) return;
    const data = await peopleCommand('/v1/accounts/reset', { user: account.name });
    if (!data) return;
    $('invite-link').textContent = 'Send this link to ' + account.name + ', privately: ' + inviteLink(data.code);
    $('invite-link').hidden = false;
  }

  async function removeAccount(account) {
    if (!(await confirmAction('Take out ' + account.name + '\'s account? Their sessions end at once.', 'Take out'))) return;
    await peopleCommand('/v1/accounts/remove', { user: account.name });
  }

  // ---------- audit

  async function loadAudit() {
    const data = await api('/v1/audit');
    const body = $('audit-body');
    body.replaceChildren();
    data.lines.slice().reverse().forEach((entry) => {
      const row = element('tr', null, entry.ok ? '' : 'refused');
      row.append(element('td', new Date(entry.time * 1000).toLocaleString()), element('td', (entry.actor || '-') + (entry.role && entry.role !== 'none' ? ' (' + entry.role + ')' : '')),
        element('td', entry.via), element('td', entry.action), element('td', entry.target || '-'),
        element('td', entry.reason || '-'), element('td', entry.ok ? 'yes' : 'no'));
      body.append(row);
    });
  }

  // ---------- my account

  async function loadAccount() {
    const data = await api('/v1/session');
    session = data;
    $('account-facts').replaceChildren(element('dt', 'Name'), element('dd', data.name), element('dt', 'Role'), element('dd', data.role));
    // (the second factor: the box is its state. Ticking it shows the QR
    // code and asks for a first code; clearing it asks for the password and
    // a code)
    $('totp-toggle').checked = !!data.totp;
    $('totp-setup').hidden = true;
    $('totp-off-form').hidden = true;
    $('totp-facts').hidden = !data.totp || !$('totp-recovery').hidden;
    $('totp-left').textContent = String(data.recovery_codes || 0);
    $('bind-state').textContent = data.key
      ? 'Your account is bound to your game (moderator key ' + data.key.slice(0, 8) + '...): in the game, your role is your account\'s.'
      : 'Bind your account to your Chupathingy game, so it has your role in the game: join the server, find your number in Players, and ask your game; it asks you to confirm.';
    $('unbind').hidden = !data.key;
  }

  async function totpToggle() {
    const on = $('totp-toggle').checked;
    $('totp-setup').hidden = true;
    $('totp-off-form').hidden = true;
    if (on === !!session.totp) return;
    if (!on) {
      $('totp-off-form').hidden = false;
      $('totp-off-password').focus();
      return;
    }
    try {
      const data = await api('/v1/account/totp/begin', { body: {} });
      $('totp-setup').hidden = false;
      $('totp-secret').textContent = data.secret;
      drawQr($('totp-qr'), data.qr);
      $('totp-code').focus();
    } catch (error) {
      $('totp-toggle').checked = false;
      failed(error);
    }
  }

  async function totpDisable(event) {
    event.preventDefault();
    try {
      const data = await api('/v1/account/totp/disable', {
        body: { password: $('totp-off-password').value, code: $('totp-off-code').value.trim() },
      });
      $('totp-off-password').value = '';
      $('totp-off-code').value = '';
      show(data.message);
      await loadAccount();
    } catch (error) {
      failed(error);
    }
  }

  // the recovery codes, shown once as the second factor is turned on, until
  // "Saved"
  function showRecovery(codes) {
    const list = $('totp-recovery-list');
    list.replaceChildren();
    codes.forEach((code) => list.append(element('li', code)));
    $('totp-recovery').hidden = false;
    $('totp-facts').hidden = true;
  }

  function drawQr(canvas, rows) {
    const context = canvas.getContext('2d');
    context.fillStyle = '#ffffff';
    context.fillRect(0, 0, canvas.width, canvas.height);
    if (!rows) return;
    const size = rows.length + 8;
    const cell = Math.floor(canvas.width / size);
    context.fillStyle = '#000000';
    rows.forEach((row, y) => {
      for (let x = 0; x < row.length; x += 1) {
        if (row[x] === '1') context.fillRect((x + 4) * cell, (y + 4) * cell, cell, cell);
      }
    });
  }

  async function totpEnable(event) {
    event.preventDefault();
    try {
      const data = await api('/v1/account/totp/enable', { body: { code: $('totp-code').value.trim() } });
      $('totp-code').value = '';
      $('totp-setup').hidden = true;
      show(data.message);
      const fresh = await api('/v1/session');
      loggedIn(fresh);
      select('account');
      if (data.recovery_codes) showRecovery(data.recovery_codes);
    } catch (error) {
      failed(error);
    }
  }

  async function bind(event) {
    event.preventDefault();
    try {
      await api('/v1/account/bind', { body: { player: $('bind-player').value } });
      show('Asked your game: confirm there (A).');
      const deadline = Date.now() + 130000;
      const names = { accepted: 'Bound.', declined: 'Your game declined.', no_player: 'No such player.', not_delta: 'That player\'s game is not a Chupathingy game that speaks Delta Peer: it cannot be bound.', expired: 'Nobody answered in the game.' };
      while (Date.now() < deadline) {
        await new Promise((resolve) => setTimeout(resolve, 2000));
        const state = await api('/v1/account/bind', { background: true });
        if (names[state.state]) {
          show(names[state.state], state.state !== 'accepted');
          break;
        }
      }
      await loadAccount();
    } catch (error) {
      failed(error);
    }
  }

  async function unbind() {
    try {
      await api('/v1/account/unbind', { body: {} });
      await loadAccount();
    } catch (error) {
      failed(error);
    }
  }

  async function changePassword(event) {
    event.preventDefault();
    try {
      const data = await api('/v1/account/password', { body: { password: $('password-old').value, new_password: $('password-new').value } });
      $('password-old').value = '';
      $('password-new').value = '';
      show(data.message);
    } catch (error) {
      failed(error);
    }
  }

  // the name and the most players, each sent only if it changed
  async function setNameAndPlayers(event) {
    event.preventDefault();
    const find = (key) => settingsShown.find((entry) => entry.key === key) || {};
    const name = $('name-input').value.trim();
    const most = parseInt($('max-input').value, 10);
    const maximum = parseInt($('max-input').max, 10) || 128;
    if (!(most >= 1 && most <= maximum)) {
      show('Most players is a number from 1 to ' + maximum + '.', true);
      return;
    }
    try {
      const said = [];
      if (name !== find('name').value) {
        const result = await api('/v1/command', { body: { command: 'sv_name ' + quote(name) } });
        said.push(result.output.trim());
        if (!result.ok) return show(said.join('\n'), true);
      }
      if (String(most) !== find('maximum_players').value) {
        const result = await api('/v1/command', { body: { command: 'sv_maxplayers ' + most } });
        said.push(result.output.trim());
        if (!result.ok) return show(said.join('\n'), true);
      }
      show(said.join('\n') || 'Nothing changed.');
      await loadSettings();
    } catch (error) {
      failed(error);
    }
  }

  // ---------- start

  document.addEventListener('DOMContentLoaded', () => {
    $('login-form').addEventListener('submit', login);
    $('token-form').addEventListener('submit', tokenLogin);
    $('setup-form').addEventListener('submit', setup);
    $('first-run-form').addEventListener('submit', firstRunStart);
    $('first-run-playlist').addEventListener('change', firstRunGames);
    $('first-run-link-go').addEventListener('click', firstRunLink);
    $('first-run-done').addEventListener('click', () => firstRunDone('status'));
    $('set-form').addEventListener('submit', saveSetting);
    $('history-form').addEventListener('submit', (event) => {
      event.preventDefault();
      historyAsked = $('history-query').value.trim();
      refresh(false);
    });
    $('say-form').addEventListener('submit', async (event) => {
      event.preventDefault();
      try {
        await command('sv_say ' + quote($('say-text').value));
        $('say-text').value = '';
      } catch (error) {
        failed(error);
      }
    });
    $('link-start').addEventListener('click', linkStart);
    $('link-stop').addEventListener('click', linkStop);
    $('playlist-new-form').addEventListener('submit', (event) => {
      event.preventDefault();
      const from = $('playlist-new-from').value;
      editing = $('playlist-new-name').value.trim();
      playlistCommand('sv_playlist_new ' + editing + (from ? ' ' + from : ''));
    });
    $('editor-add-form').addEventListener('submit', (event) => {
      event.preventDefault();
      playlistCommand('sv_playlist_add ' + editing + ' ' + quote($('editor-map').value) + ' ' + quote($('editor-type').value));
    });
    $('editor-use').addEventListener('click', async () => {
      if (await confirmAction('Play ' + editing + ' from the next game (now, in the lobby)?', 'Play')) playlistCommand('sv_playlist_use ' + editing);
    });
    $('editor-delete').addEventListener('click', async () => {
      if (await confirmAction('Delete the playlist ' + editing + '?', 'Delete')) {
        const name = editing;
        editing = '';
        $('playlist-editor').hidden = true;
        playlistCommand('sv_playlist_delete ' + name);
      }
    });
    $('gametype-new-form').addEventListener('submit', (event) => {
      event.preventDefault();
      const name = $('gametype-new-name').value.trim();
      gametypeCommand('sv_gametype_new ' + name + ' ' + $('gametype-new-base').value, name);
      $('gametype-new-name').value = '';
    });
    $('gametype-import').addEventListener('click', () => $('gametype-import-file').click());
    $('gametype-import-file').addEventListener('change', importGametype);
    $('invite-form').addEventListener('submit', makeInvite);
    $('mod-add-form').addEventListener('submit', addModerator);
    $('require-2fa').addEventListener('change', () => peopleCommand('/v1/accounts/require_2fa', { value: $('require-2fa').checked ? 'true' : 'false' }));
    $('totp-toggle').addEventListener('change', totpToggle);
    $('totp-enable-form').addEventListener('submit', totpEnable);
    $('totp-off-form').addEventListener('submit', totpDisable);
    $('totp-recovery-done').addEventListener('click', () => {
      $('totp-recovery').hidden = true;
      $('totp-recovery-list').replaceChildren();
      $('totp-facts').hidden = !session.totp;
    });
    $('totp-recovery-copy').addEventListener('click', () => {
      const text = Array.from($('totp-recovery-list').children).map((node) => node.textContent).join('\n');
      navigator.clipboard.writeText(text).then(() => show('Copied.'), () => show('Could not copy.', true));
    });
    $('bind-form').addEventListener('submit', bind);
    $('unbind').addEventListener('click', unbind);
    $('password-form').addEventListener('submit', changePassword);
    $('logout').addEventListener('click', logout);
    document.querySelectorAll('.tabs button').forEach((node) => {
      node.addEventListener('click', () => select(node.dataset.tab));
    });
    $('map-form').addEventListener('submit', playMap);
    $('skip').addEventListener('click', skip);
    $('end-game').addEventListener('click', endGame);
    $('lock-toggle').addEventListener('click', toggleLock);
    $('reports-closed').addEventListener('change', () => loadReports().catch(failed));
    $('name-form').addEventListener('submit', setNameAndPlayers);
    $('set-key').addEventListener('change', settingKind);
    $('link-copy').addEventListener('click', copyLink);
    $('totp-nudge-go').addEventListener('click', () => select('account'));
    $('totp-nudge-later').addEventListener('click', nudgeLater);
    // (every table's cells named by their columns, for the narrow layout's cards)
    new MutationObserver(() => {
      document.querySelectorAll('.table-wrap table').forEach((table) => {
        const names = Array.from(table.querySelectorAll('thead th')).map((node) => node.textContent.trim());
        table.querySelectorAll('tbody tr').forEach((row) => {
          Array.from(row.children).forEach((cell, index) => {
            if (!cell.hasAttribute('data-label')) cell.setAttribute('data-label', cell.colSpan > 1 ? '' : names[index] || '');
          });
        });
      });
    }).observe($('app'), { childList: true, subtree: true });
    $('log-clear').addEventListener('click', () => $('log-lines').replaceChildren());
    $('command-form').addEventListener('submit', runCommand);
    window.addEventListener('hashchange', () => {
      const hash = location.hash.slice(1);
      if (hash.startsWith('setup=') || hash.startsWith('invite=')) {
        showSetup(hash.startsWith('setup=') ? 'setup' : 'invite', hash.slice(hash.indexOf('=') + 1));
        return;
      }
      if (csrf && hash !== tab) select(hash);
    });
    document.addEventListener('visibilitychange', () => {
      if (!document.hidden && csrf) refresh(true);
    });
    // (the certificate's fingerprint, to check against the one the server
    // printed; whether there is an owner yet)
    const helloAsked = getHello().then((hello) => {
      if (hello.tls) {
        $('fingerprint-hint').textContent = 'This panel\'s certificate is the server\'s own. Check that your browser shows the SHA-256 fingerprint the server printed: ' + hello.fingerprint;
        $('fingerprint-hint').hidden = false;
      }
    }).catch(() => {});
    const hash = location.hash.slice(1);
    if (hash.startsWith('setup=') || hash.startsWith('invite=')) {
      showSetup(hash.startsWith('setup=') ? 'setup' : 'invite', hash.slice(hash.indexOf('=') + 1));
      return;
    }
    api('/v1/session').then(loggedIn).catch(async (error) => {
      loggedOut(error instanceof Unauthorized ? '' : error.message);
      // (no owner yet: the setup's form, for the code the server printed)
      await helloAsked;
      if (hello.setup && !csrf) showSetup('setup', '');
    });
  });
})();
