#!/usr/bin/env node
// Renders the Clay config page HTML for a given platform to stdout.
//
// Used by emu-config.py: Chrome's Local Network Access policy blocks the
// stock `pebble emu-app-config` flow (public clay.pebble.com proxy page ->
// localhost), so we build the identical page locally and open it as file://
// instead. Runs our real src/pkjs/config.js through the real @rebble/clay,
// with just enough Pebble/localStorage stubbed to satisfy it.
'use strict';
var Module = require('module');
var path = require('path');
var root = path.join(__dirname, '..');

// 'message_keys' only exists inside the SDK's webpack build; feed Clay the
// generated mapping instead (requires a prior `pebble build`).
var messageKeys = require(path.join(root, 'build', 'js', 'message_keys.json'));
var origLoad = Module._load;
Module._load = function(request) {
  if (request === 'message_keys') {
    return messageKeys;
  }
  return origLoad.apply(this, arguments);
};

var platform = process.argv[2] || 'basalt';
var settingsJson = process.env.CLAY_SETTINGS || '{}';

var listeners = {};
global.localStorage = {
  getItem: function(key) { return key === 'clay-settings' ? settingsJson : null; },
  setItem: function() {}
};
global.Pebble = {
  platform: 'pypkjs',
  addEventListener: function(event, fn) { listeners[event] = fn; },
  openURL: function(url) { global.__configUrl = url; },
  getActiveWatchInfo: function() {
    return {
      platform: platform,
      model: 'qemu_platform_' + platform,
      language: 'en_US',
      firmware: { major: 4, minor: 9, patch: 0, suffix: '' }
    };
  },
  getAccountToken: function() { return '0123456789abcdef0123456789abcdef'; },
  getWatchToken: function() { return '0123456789abcdef0123456789abcdef'; },
  sendAppMessage: function() {}
};

var Clay = require(path.join(root, 'node_modules', '@rebble', 'clay', 'dist', 'js', 'index.js'));
var config = require(path.join(root, 'src', 'pkjs', 'config.js'));
new Clay(config);
listeners.showConfiguration();

var url = global.__configUrl;
var html = decodeURIComponent(url.split('#').slice(1).join('#'));

// `pebble emu-app-config --file` passes its return URL as a ?return_to=
// query parameter (the public proxy page would normally substitute the
// placeholder); make the page read it from location.search itself.
html = html.replace(
    "'$$$RETURN_TO$$$'",
    "decodeURIComponent((location.search.match(/[?&]return_to=([^&]*)/) || " +
    "[0, 'pebblejs%3A%2F%2Fclose%23'])[1])");

process.stdout.write(html);
