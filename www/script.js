'use strict';

const log = document.getElementById('log');

function entry(cls, html) {
  const div = document.createElement('div');
  div.className = `entry ${cls}`;
  div.innerHTML = html;
  log.prepend(div);
}

function pill(method) {
  const cls = method === 'POST' ? 'pill-post' : 'pill-get';
  return `<span class="pill ${cls}">${method}</span>`;
}

async function request(method, path, body) {
  const opts = { method };
  if (body !== undefined) {
    opts.headers = { 'Content-Type': 'text/plain' };
    opts.body = body;
  }

  try {
    const res = await fetch(path, opts);
    const text = await res.text();
    const status = res.status;
    const cls = status >= 200 && status < 300 ? 'ok' : 'err';
    entry(cls, `${pill(method)} <strong>${status}</strong> ${path} — ${text.slice(0, 120)}`);
  } catch (e) {
    entry('err', `${pill(method)} network error on ${path}: ${e.message}`);
  }
}

document.getElementById('btn-get-index').addEventListener('click', () => {
  request('GET', '/');
});

document.getElementById('btn-get-css').addEventListener('click', () => {
  request('GET', '/style.css');
});

document.getElementById('btn-get-js').addEventListener('click', () => {
  request('GET', '/script.js');
});

document.getElementById('btn-get-404').addEventListener('click', () => {
  request('GET', '/does-not-exist.html');
});

document.getElementById('btn-post-echo').addEventListener('click', () => {
  request('POST', '/echo', 'hello from the browser');
});

document.getElementById('btn-traversal').addEventListener('click', () => {
  request('GET', '/../../../etc/passwd');
});

entry('info', 'Ready — click a button to send a request.');
