/*
 * Common JavaScript for the LED matrix control site.
 * This file handles user authentication on the login page
 * and provides helper functions on the control panel page
 * for communicating with the ESP32 over HTTP.
 */

// In a real deployment these credentials should be stored securely
// and never exposed to the browser. For demonstration purposes
// we hard‑code a default username/password pair here. Replace
// these values with your own credentials before deploying.
const CONFIG = {
  username: 'admin',
  password: 'password123'
};

/**
 * Attempt to log a user in.
 * Compares the provided username/password against the stored values.
 * If successful, stores an auth flag in localStorage and redirects
 * to the control panel.
 */
function login() {
  const userEl = document.getElementById('username');
  const passEl = document.getElementById('password');
  const errorEl = document.getElementById('error');
  const u = userEl ? userEl.value.trim() : '';
  const p = passEl ? passEl.value : '';
  if (u === CONFIG.username && p === CONFIG.password) {
    // simple auth token; in production use a proper session mechanism
    localStorage.setItem('auth', 'true');
    errorEl && (errorEl.textContent = '');
    window.location.href = 'index.html';
  } else {
    errorEl && (errorEl.textContent = 'Invalid username or password');
  }
}

/**
 * Verify that the user has authenticated. If not, redirect
 * back to the login page. This function should be called at
 * the start of index.html.
 */
function checkAuth() {
  const auth = localStorage.getItem('auth');
  if (!auth || auth !== 'true') {
    window.location.href = 'login.html';
  }
}

/**
 * Log the user out by removing the auth flag.
 */
function logout() {
  localStorage.removeItem('auth');
  window.location.href = 'login.html';
}

/**
 * Retrieve the configured ESP32 IP address from local storage.
 */
function getESP32IP() {
  return localStorage.getItem('esp32ip') || '';
}

/**
 * Save an ESP32 IP address into local storage.
 * Accepts either just the host (e.g. 192.168.4.1) or a full URL.
 */
function saveESP32IP(ip) {
  // strip protocol if present
  ip = ip.replace(/^https?:\/\//, '');
  ip = ip.replace(/\/$/, '');
  localStorage.setItem('esp32ip', ip);
}

/**
 * Build a URL for a given endpoint and query params.
 * Returns a string like `http://<ip>/<endpoint>?key=value&...`.
 */
function buildUrl(endpoint, params = {}) {
  const ip = getESP32IP();
  if (!ip) {
    throw new Error('ESP32 IP address is not set. Please specify it first.');
  }
  let url = `http://${ip}/${endpoint}`;
  const query = new URLSearchParams(params).toString();
  if (query) url += `?${query}`;
  return url;
}

/**
 * Send an HTTP GET request to the ESP32 with optional query parameters.
 * Returns a promise that resolves with the response text.
 */
function sendRequest(endpoint, params = {}) {
  let url;
  try {
    url = buildUrl(endpoint, params);
  } catch (err) {
    return Promise.reject(err.message);
  }
  return fetch(url)
    .then(res => {
      if (!res.ok) throw new Error(`HTTP error ${res.status}`);
      return res.text();
    });
}

// ------------------- Control panel functions -------------------

/**
 * Update the status message displayed to the user.
 */
function setStatus(msg, isError = false) {
  const statusEl = document.getElementById('status');
  if (statusEl) {
    statusEl.textContent = msg;
    statusEl.style.color = isError ? '#ff6b6b' : '#78c0a8';
  }
}

// Handler functions bound to UI controls. Each function calls
// `sendRequest()` with the appropriate endpoint and parameters
// then updates the status message with the server response.
function updateText() {
  const input = document.getElementById('textInput');
  const text = input ? input.value : '';
  sendRequest('setText', { text })
    .then(resp => setStatus(resp))
    .catch(err => setStatus(err, true));
}

function updateScroll() {
  const cb = document.getElementById('scrollToggle');
  const value = cb && cb.checked ? 1 : 0;
  sendRequest('scroll', { value })
    .then(resp => setStatus(resp))
    .catch(err => setStatus(err, true));
}

function updateScrollSpeed() {
  const range = document.getElementById('scrollSpeed');
  const value = range ? range.value : 50;
  document.getElementById('scrollSpeedValue').textContent = value;
  sendRequest('speed', { value })
    .then(resp => setStatus(resp))
    .catch(err => setStatus(err, true));
}

function updateBrightness() {
  const range = document.getElementById('brightness');
  const value = range ? range.value : 100;
  document.getElementById('brightnessValue').textContent = value;
  sendRequest('brightness', { value })
    .then(resp => setStatus(resp))
    .catch(err => setStatus(err, true));
}

function updateColor() {
  const picker = document.getElementById('textColor');
  const value = picker ? picker.value : '#ffffff';
  // send hex color without '#'
  const hex = value.replace('#', '');
  sendRequest('color', { value: hex })
    .then(resp => setStatus(resp))
    .catch(err => setStatus(err, true));
}

function updateRainbow() {
  const cb = document.getElementById('rainbowToggle');
  const value = cb && cb.checked ? 1 : 0;
  sendRequest('rainbow', { value })
    .then(resp => setStatus(resp))
    .catch(err => setStatus(err, true));
}

function updateFont() {
  const sel = document.getElementById('fontSelect');
  const value = sel ? sel.value : '0';
  sendRequest('font', { value })
    .then(resp => setStatus(resp))
    .catch(err => setStatus(err, true));
}

function updateSize() {
  const sel = document.getElementById('sizeSelect');
  const value = sel ? sel.value : '9';
  sendRequest('size', { value })
    .then(resp => setStatus(resp))
    .catch(err => setStatus(err, true));
}

function saveSettings() {
  sendRequest('save')
    .then(resp => setStatus(resp))
    .catch(err => setStatus(err, true));
}

function resetDevice() {
  if (!confirm('Are you sure you want to reset the display? This will restart the ESP32.')) return;
  sendRequest('reset')
    .then(resp => setStatus(resp))
    .catch(err => setStatus(err, true));
}

function saveIP() {
  const ipInput = document.getElementById('ipInput');
  const ip = ipInput ? ipInput.value.trim() : '';
  if (!ip) {
    setStatus('IP address cannot be empty', true);
    return;
  }
  saveESP32IP(ip);
  setStatus(`Saved ESP32 IP: ${ip}`);
}

/**
 * Initialize the control panel: set form values from storage
 * and attach event listeners.
 */
function initControlPanel() {
  checkAuth();
  // Populate IP field
  const ip = getESP32IP();
  const ipInput = document.getElementById('ipInput');
  if (ipInput) ipInput.value = ip;
  // Attach events
  const textBtn = document.getElementById('setTextBtn');
  textBtn && textBtn.addEventListener('click', updateText);
  const scrollCb = document.getElementById('scrollToggle');
  scrollCb && scrollCb.addEventListener('change', updateScroll);
  const scrollRange = document.getElementById('scrollSpeed');
  scrollRange && scrollRange.addEventListener('input', updateScrollSpeed);
  const brightnessRange = document.getElementById('brightness');
  brightnessRange && brightnessRange.addEventListener('input', updateBrightness);
  const colorPicker = document.getElementById('textColor');
  colorPicker && colorPicker.addEventListener('input', updateColor);
  const rainbowCb = document.getElementById('rainbowToggle');
  rainbowCb && rainbowCb.addEventListener('change', updateRainbow);
  const fontSelect = document.getElementById('fontSelect');
  fontSelect && fontSelect.addEventListener('change', updateFont);
  const sizeSelect = document.getElementById('sizeSelect');
  sizeSelect && sizeSelect.addEventListener('change', updateSize);
  document.getElementById('saveBtn')?.addEventListener('click', saveSettings);
  document.getElementById('resetBtn')?.addEventListener('click', resetDevice);
  document.getElementById('saveIpBtn')?.addEventListener('click', saveIP);
  document.getElementById('logoutBtn')?.addEventListener('click', logout);
  // initialize displayed numeric values
  document.getElementById('scrollSpeedValue').textContent = document.getElementById('scrollSpeed').value;
  document.getElementById('brightnessValue').textContent = document.getElementById('brightness').value;
}

// If the page includes an element with id="controlPanel", initialize it
document.addEventListener('DOMContentLoaded', () => {
  if (document.getElementById('controlPanel')) {
    initControlPanel();
  }
});