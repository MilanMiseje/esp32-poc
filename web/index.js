const menu = document.getElementById('menu');
document.addEventListener('click', event => {
    if (!menu.contains(event.target)) menu.open = false;
});
document.addEventListener('keydown', event => {
    if (event.key === 'Escape' && menu.open) {
        menu.open = false;
        menu.querySelector('summary').focus();
    }
});

const status = document.getElementById('status');
const muted = document.getElementById('muted');
const muteStatus = document.getElementById('mute-status');
const wsProtocol = location.protocol === 'https:' ? 'wss:' : 'ws:';
let socket = null;
let retryTimer = null;
let pageActive = true;
let muteLoaded = false;
let isMuted = false;

function updateMuteButton() {
    muted.textContent = isMuted ? 'Zapnúť' : 'Stlmiť';
    muted.setAttribute('aria-pressed', String(isMuted));
}

function retry(action) {
    if (!pageActive || retryTimer !== null) return;
    retryTimer = setTimeout(() => {
        retryTimer = null;
        if (pageActive) action();
    }, 2000);
}

function connect() {
    if (!pageActive || socket !== null) return;
    status.textContent = 'Pripájam WebSocket...';
    const connection = new WebSocket(wsProtocol + '//' + location.host + '/ws');
    socket = connection;

    connection.addEventListener('open', () => {
        if (socket !== connection || !pageActive) return;
        status.textContent = 'WebSocket pripojený.';
        loadMute(connection);
    });

    connection.addEventListener('message', event => {
        if (socket !== connection || typeof event.data !== 'string') return;
        if (event.data.startsWith('M:ERR:')) {
            muteStatus.textContent = 'Chyba pri nastavovaní stlmenia.';
            muted.disabled = false;
        } else if (event.data === 'M:OK:0' || event.data === 'M:OK:1') {
            isMuted = event.data === 'M:OK:1';
            updateMuteButton();
            muted.disabled = false;
            muteStatus.textContent = isMuted ? 'Stlmené.' : 'Zvuk zapnutý.';
        }
    });

    connection.addEventListener('close', () => {
        if (socket !== connection) return;
        socket = null;
        muteLoaded = false;
        muted.disabled = true;
        clearTimeout(retryTimer);
        retryTimer = null;
        if (pageActive) {
            status.textContent = 'WebSocket je odpojený. Pripájam znova...';
            muteStatus.textContent = 'Spojenie je odpojené.';
            retry(connect);
        }
    });

    connection.addEventListener('error', () => {
        if (socket === connection && pageActive) {
            status.textContent = 'Chyba WebSocket spojenia.';
            muteStatus.textContent = 'Chyba WebSocket spojenia.';
        }
    });
}

async function setLed(state) {
    status.textContent = 'Odosielam...';
    try {
        const response = await fetch('/led/' + state, { method: 'POST' });
        if (!response.ok) throw new Error(httpError(response.status));
        status.textContent = state === 'on' ? 'LED je zapnutá.' : 'LED je vypnutá.';
    } catch (error) {
        status.textContent = 'Chyba pri ovládaní LED: ' + error.message;
    }
}

async function loadMute(connection) {
    muteStatus.textContent = 'Načítavam stav stlmenia...';
    try {
        const response = await fetch('/dds/state');
        if (!response.ok) throw new Error(httpError(response.status));
        const state = await response.json();
        if (typeof state.muted !== 'boolean') {
            throw new Error('Neplatný stav stlmenia');
        }
        if (!pageActive || socket !== connection ||
            connection.readyState !== WebSocket.OPEN) return;
        isMuted = state.muted;
        updateMuteButton();
        muteLoaded = true;
        muted.disabled = false;
        muteStatus.textContent = state.muted ? 'Stlmené.' : 'Zvuk zapnutý.';
    } catch (error) {
        if (!pageActive || socket !== connection) return;
        muteStatus.textContent = 'Nepodarilo sa načítať stav stlmenia: ' +
                                 error.message + ' Skúšam znova...';
        retry(() => loadMute(connection));
    }
}

muted.addEventListener('click', () => {
    if (!muteLoaded || socket === null || socket.readyState !== WebSocket.OPEN) return;
    muteStatus.textContent = 'Odosielam...';
    muted.disabled = true;
    socket.send(isMuted ? 'M:0' : 'M:1');
});

document.getElementById('led-on').addEventListener('click', () => setLed('on'));
document.getElementById('led-off').addEventListener('click', () => setLed('off'));
window.addEventListener('pagehide', () => {
    pageActive = false;
    clearTimeout(retryTimer);
    retryTimer = null;
    muteLoaded = false;
    muted.disabled = true;
    if (socket !== null) {
        const connection = socket;
        socket = null;
        connection.close();
    }
});
window.addEventListener('pageshow', event => {
    if (event.persisted) {
        pageActive = true;
        connect();
    }
});
connect();
