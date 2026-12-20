const form = document.getElementById('envelope-form');
const status = document.getElementById('status');
const sustain = document.getElementById('sustain-ms');
const frequency = document.getElementById('frequency');
const frequencyValue = document.getElementById('frequency-value');
const frequencyStatus = document.getElementById('frequency-status');
const ledBrightness = document.getElementById('led-brightness');
const ledBrightnessValue = document.getElementById('led-brightness-value');
const ledStatus = document.getElementById('led-status');
const volume = document.getElementById('volume');
const volumeValue = document.getElementById('volume-value');
const volumeStatus = document.getElementById('volume-status');
const backButton = document.getElementById('back');
let envelopeLoaded = false;
let frequencyLoaded = false;
let brightnessLoaded = false;
let volumeLoaded = false;
let livePending = false;
let liveTimer = null;
let liveRequest = null;
let submitting = false;

function updateBackButton() {
    backButton.disabled = submitting || liveRequest !== null || liveTimer !== null;
}

function allSettingsLoaded() {
    return envelopeLoaded && frequencyLoaded && brightnessLoaded && volumeLoaded;
}

function envelopeIsValid() {
    return Number(form.elements.attack_ms.value) +
           Number(form.elements.release_ms.value) <= Number(form.elements.on_ms.value);
}

function settingsData(save) {
    const data = new URLSearchParams(new FormData(form));
    data.set('save', save ? '1' : '0');
    return data;
}

async function postSettings(data) {
    const response = await fetch('/dds/settings', {
        method: 'POST',
        headers: { 'Content-Type': 'application/x-www-form-urlencoded' },
        body: data,
    });
    if (!response.ok) throw new Error(httpError(response.status));
}

function showAppliedSettings() {
    ledStatus.textContent = 'Jas LED: ' + ledBrightness.value + '%';
    volumeStatus.textContent = 'Hlasitosť: ' + volume.value + '%';
    frequencyStatus.textContent = 'Frekvencia: ' + frequency.value + ' Hz';
}

function scheduleLiveUpdate() {
    livePending = true;
    clearTimeout(liveTimer);
    liveTimer = null;
    if (!allSettingsLoaded()) {
        status.textContent = 'Zmena čaká na načítanie nastavení.';
        updateBackButton();
        return;
    }
    if (submitting) {
        updateBackButton();
        return;
    }
    if (!form.checkValidity() || !envelopeIsValid()) {
        status.textContent = 'Zadajte platné nastavenia; nábeh a dobeh musia byť v čase zapnutia.';
        updateBackButton();
        return;
    }
    status.textContent = 'Používam zmeny...';
    if (liveRequest === null) {
        liveTimer = setTimeout(sendLiveUpdate, 100);
    }
    updateBackButton();
}

async function sendLiveUpdate() {
    liveTimer = null;
    if (!livePending || liveRequest !== null || submitting ||
        !allSettingsLoaded() || !form.checkValidity() || !envelopeIsValid()) {
        updateBackButton();
        return;
    }

    livePending = false;
    liveRequest = postSettings(settingsData(false));
    updateBackButton();
    try {
        await liveRequest;
        if (!livePending && !submitting) {
            showAppliedSettings();
            status.textContent = 'Zmeny použité.';
        }
    } catch (error) {
        status.textContent = 'Nepodarilo sa použiť nastavenia: ' + error.message;
    } finally {
        liveRequest = null;
        if (livePending && !submitting) scheduleLiveUpdate();
        updateBackButton();
    }
}

function settingsLoaded() {
    if (allSettingsLoaded() && livePending) scheduleLiveUpdate();
}

function updateSustain() {
    const on = Number(form.elements.on_ms.value);
    const attack = Number(form.elements.attack_ms.value);
    const release = Number(form.elements.release_ms.value);
    const hold = on - attack - release;
    sustain.textContent = hold >= 0 ? hold + ' ms' : 'Neplatné nastavenie';
}

async function loadSettings() {
    try {
        const response = await fetch('/dds/envelope');
        if (!response.ok) throw new Error(httpError(response.status));
        const settings = await response.json();
        for (const name of ['attack_ms', 'on_ms', 'release_ms', 'off_ms']) {
            if (!Number.isInteger(settings[name])) throw new Error('Neplatné nastavenia');
            form.elements[name].value = settings[name];
        }
        for (const name of ['attack_ms', 'on_ms', 'release_ms', 'off_ms']) {
            form.elements[name].disabled = false;
        }
        updateSustain();
        envelopeLoaded = true;
        if (!livePending) status.textContent = 'Nastavenia načítané.';
        settingsLoaded();
    } catch (error) {
        status.textContent = 'Nepodarilo sa načítať nastavenia: ' + error.message;
    }
}

async function loadFrequency() {
    try {
        const response = await fetch('/dds/frequency');
        if (!response.ok) throw new Error(httpError(response.status));
        const value = await response.text();
        if (!/^\d{5}$/.test(value) || Number(value) < 16000 || Number(value) > 20000) {
            throw new Error('Neplatná frekvencia');
        }
        frequency.value = value;
        frequencyValue.textContent = value + ' Hz';
        frequency.disabled = false;
        frequencyLoaded = true;
        frequencyStatus.textContent = 'Frekvencia: ' + value + ' Hz';
        settingsLoaded();
    } catch (error) {
        frequencyStatus.textContent = 'Nepodarilo sa načítať frekvenciu: ' + error.message;
    }
}

async function loadLedBrightness() {
    try {
        const response = await fetch('/led/brightness');
        if (!response.ok) throw new Error(httpError(response.status));
        const value = await response.text();
        if (!/^\d{1,3}$/.test(value) || Number(value) > 100) {
            throw new Error('Neplatný jas LED');
        }
        ledBrightness.value = value;
        ledBrightnessValue.textContent = value + '%';
        brightnessLoaded = true;
        ledBrightness.disabled = false;
        ledStatus.textContent = 'Jas LED načítaný.';
        settingsLoaded();
    } catch (error) {
        ledStatus.textContent = 'Nepodarilo sa načítať jas LED: ' + error.message;
    }
}

async function loadVolume() {
    try {
        const response = await fetch('/dds/volume');
        if (!response.ok) throw new Error(httpError(response.status));
        const value = await response.text();
        if (!/^\d{1,3}$/.test(value) || Number(value) > 100) {
            throw new Error('Neplatná hlasitosť');
        }
        volume.value = value;
        volumeValue.textContent = value + '%';
        volume.disabled = false;
        volumeLoaded = true;
        volumeStatus.textContent = 'Hlasitosť načítaná.';
        settingsLoaded();
    } catch (error) {
        volumeStatus.textContent = 'Nepodarilo sa načítať hlasitosť: ' + error.message;
    }
}

frequency.addEventListener('input', () => {
    frequencyValue.textContent = frequency.value + ' Hz';
    frequencyStatus.textContent = 'Odosielam...';
    scheduleLiveUpdate();
});

ledBrightness.addEventListener('input', () => {
    ledBrightnessValue.textContent = ledBrightness.value + '%';
    ledStatus.textContent = 'Odosielam...';
    scheduleLiveUpdate();
});

volume.addEventListener('input', () => {
    volumeValue.textContent = volume.value + '%';
    volumeStatus.textContent = 'Odosielam...';
    scheduleLiveUpdate();
});

for (const input of ['attack_ms', 'on_ms', 'release_ms', 'off_ms']) {
    form.elements[input].addEventListener('input', () => {
        updateSustain();
        scheduleLiveUpdate();
    });
}

async function saveSettings() {
    if (!allSettingsLoaded() || submitting) {
        status.textContent = 'Najskôr sa musia načítať nastavenia zariadenia.';
        return;
    }
    if (!form.reportValidity()) return;
    if (!envelopeIsValid()) {
        status.textContent = 'Nábeh a dobeh musia byť kratšie alebo rovné času zapnutia.';
        return;
    }

    status.textContent = 'Ukladám...';
    const data = settingsData(true);
    const controls = Array.from(form.elements, control => [control, control.disabled]);
    submitting = true;
    clearTimeout(liveTimer);
    liveTimer = null;
    livePending = false;
    for (const [control] of controls) control.disabled = true;
    try {
        if (liveRequest !== null) await liveRequest;
        await postSettings(data);
        showAppliedSettings();
        status.textContent = 'Všetky nastavenia uložené.';
    } catch (error) {
        status.textContent = 'Nepodarilo sa použiť nastavenia: ' + error.message;
    } finally {
        for (const [control, disabled] of controls) control.disabled = disabled;
        submitting = false;
        updateBackButton();
    }
}

document.getElementById('save').addEventListener('click', saveSettings);
backButton.addEventListener('click', () => { location.href = '/'; });

loadSettings();
loadFrequency();
loadLedBrightness();
loadVolume();
