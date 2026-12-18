'use strict';

const fs = require('node:fs');
const http = require('node:http');
const net = require('node:net');
const path = require('node:path');
const readline = require('node:readline');
const { parseArgs } = require('node:util');

const FIELDS = [
  'time_ms', 'temperature_c', 'pressure_pa', 'relative_altitude_m',
  'filtered_altitude_m', 'vertical_speed_mps', 'max_filtered_altitude_m',
];

class Telemetry {
  constructor() {
    this.sensor = [];
    this.radio = [];
    this.sensor_status = 'No sensor source configured';
    this.radio_status = 'Gqrx not connected';
    this.lastRadioTime = null;
    this.start = performance.now();
    this.demo = false;
  }

  addSensor(values) {
    if (values.length !== FIELDS.length || values.some(value => String(value).trim() === '')) {
      return false;
    }
    const numbers = values.map(Number);
    if (!numbers.every(Number.isFinite)) return false;
    const sample = Object.fromEntries(FIELDS.map((field, index) => [field, numbers[index]]));
    if (this.sensor.length && sample.time_ms < this.sensor.at(-1).time_ms) {
      this.sensor.length = 0;
    }
    this.sensor.push(sample);
    if (this.sensor.length > 18000) this.sensor.shift();
    return true;
  }

  addRadio(value) {
    if (!Number.isFinite(value)) return;
    const now = performance.now();
    this.radio.push({ time_s: (now - this.start) / 1000, dbfs: value });
    if (this.radio.length > 3600) this.radio.shift();
    this.lastRadioTime = now;
  }

  snapshot() {
    return {
      sensor: this.sensor, radio: this.radio,
      sensor_status: this.sensor_status, radio_status: this.radio_status,
      radio_age_s: this.lastRadioTime === null ? null : (performance.now() - this.lastRadioTime) / 1000,
      demo: this.demo,
    };
  }
}

async function readCsv(state, filePath) {
  const source = fs.createReadStream(filePath, { encoding: 'utf8' });
  // Telemetry rows contain only numeric fields and a fixed header.
  const lines = readline.createInterface({ input: source, crlfDelay: Infinity });
  for await (const line of lines) {
    const fields = line.replace(/^\uFEFF/, '').split(',').map(value =>
      value.trim().replace(/^"(.*)"$/, '$1'));
    state.addSensor(fields);
  }
  state.sensor_status = `Loaded CSV: ${path.basename(filePath)} (${state.sensor.length} samples)`;
}

function readSerial(state, devicePath) {
  let SerialPort;
  try {
    ({ SerialPort } = require('serialport'));
  } catch (error) {
    state.sensor_status = `USB serial unavailable. Run npm install in this folder. (${error.message})`;
    return;
  }

  function connect() {
    const port = new SerialPort({ path: devicePath, baudRate: 115200, autoOpen: false });
    let lines;
    port.on('error', error => {
      state.sensor_status = `USB error: ${error.message}`;
    });
    port.on('close', () => {
      lines?.close();
      state.sensor_status = `USB disconnected: ${devicePath}`;
      setTimeout(connect, 2000);
    });
    port.open(error => {
      if (error) {
        state.sensor_status = `USB unavailable: ${error.message}`;
        setTimeout(connect, 2000);
        return;
      }

      state.sensor_status = `USB connected: ${devicePath}`;
      lines = readline.createInterface({ input: port, crlfDelay: Infinity });
      lines.on('line', rawLine => {
        const line = rawLine.trim();
        if (line.startsWith('#')) {
          state.sensor_status = line.replace(/^#\s*/, '');
        } else if (state.addSensor(line.split(','))) {
          state.sensor_status = `Receiving USB telemetry: ${devicePath}`;
        }
      });
    });
  }

  connect();
}

function readGqrx(state, port = 7356) {
  function connect() {
    const socket = net.createConnection({ host: '127.0.0.1', port });
    socket.setTimeout(2000);
    const lines = readline.createInterface({ input: socket, crlfDelay: Infinity });
    let pollTimer;
    const request = () => {
      if (!socket.destroyed) socket.write('l STRENGTH\n');
    };
    socket.on('connect', () => {
      state.radio_status = 'Gqrx connected';
      request();
    });
    lines.on('line', line => {
      const value = line.trim() === '' ? NaN : Number(line);
      if (!Number.isFinite(value)) {
        socket.destroy(new Error(`Unexpected Gqrx response: ${line}`));
        return;
      }
      state.addRadio(value);
      pollTimer = setTimeout(request, 50);
    });
    socket.on('timeout', () => socket.destroy(new Error('Gqrx timed out')));
    socket.on('error', error => {
      state.radio_status = `Gqrx unavailable: ${error.message}`;
    });
    socket.on('close', () => {
      clearTimeout(pollTimer);
      lines.close();
      if (state.radio_status === 'Gqrx connected') state.radio_status = 'Gqrx disconnected';
      setTimeout(connect, 2000);
    });
  }
  connect();
}

function generateDemo(state) {
  state.demo = true;
  state.sensor_status = 'Simulated sensor data';
  state.radio_status = 'Simulated radio data';
  let maximumAltitude = 0;
  for (let index = 0; index <= 600; index++) {
    const seconds = index / 10;
    const altitude = Math.max(0, 180 * Math.sin(Math.PI * Math.min(seconds, 48) / 48));
    const speed = seconds < 48 ? 180 * Math.PI / 48 * Math.cos(Math.PI * seconds / 48) : 0;
    const pressure = 101325 * (1 - altitude / 44330) ** (1 / 0.1903);
    maximumAltitude = Math.max(maximumAltitude, altitude);
    state.addSensor([index * 100, 19 - altitude * 0.0065, pressure,
      altitude, altitude, speed, maximumAltitude]);
    const strength = index % 102 < 2
      ? -44 + 4 * Math.sin(seconds / 8)
      : -80 + 1.5 * Math.sin(seconds * 9);
    state.radio.push({ time_s: seconds, dbfs: strength });
  }
}

const USAGE = `Rocket telemetry dashboard
Usage: node dashboard.js [--demo | --serial DEVICE | --csv FILE] [--port 8765]

  --demo          Preview simulated sensor and radio data
  --serial DEVICE Read Nano USB telemetry at 115200 baud (npm install required)
  --csv FILE      Load recorded BMP telemetry CSV
  --port PORT     Local HTTP port (default 8765)

Without a sensor source, the dashboard monitors Gqrx radio power only.`;

async function main() {
  const { values } = parseArgs({
    options: {
      demo: { type: 'boolean' }, serial: { type: 'string' }, csv: { type: 'string' },
      port: { type: 'string', default: '8765' }, help: { type: 'boolean', short: 'h' },
    },
  });
  if (values.help) {
    console.log(USAGE);
    return;
  }
  if ([values.demo, values.serial, values.csv].filter(Boolean).length > 1) {
    throw new Error('Choose only one sensor source: --demo, --serial, or --csv.');
  }
  const port = Number(values.port);
  if (!Number.isInteger(port) || port < 1 || port > 65535) throw new Error('Invalid HTTP port.');

  const state = new Telemetry();
  if (values.demo) generateDemo(state);
  if (values.csv) await readCsv(state, values.csv);

  const html = fs.readFileSync(path.join(__dirname, 'index.html'));
  const server = http.createServer((request, response) => {
    let body, type;
    if (request.method === 'GET' && request.url === '/api/telemetry') {
      body = JSON.stringify(state.snapshot());
      type = 'application/json';
    } else if (request.method === 'GET' && request.url === '/') {
      body = html;
      type = 'text/html; charset=utf-8';
    } else {
      response.writeHead(404).end();
      return;
    }
    response.writeHead(200, { 'Content-Type': type, 'Cache-Control': 'no-store' });
    response.end(body);
  });
  server.on('error', error => {
    console.error(`Dashboard server: ${error.message}`);
    process.exitCode = 1;
  });
  server.listen(port, '127.0.0.1', () => {
    console.log(`Dashboard: http://127.0.0.1:${port}`);
    if (!values.demo) {
      if (values.serial) readSerial(state, values.serial);
      readGqrx(state);
    }
  });
}

if (require.main === module) {
  main().catch(error => {
    console.error(error.message);
    process.exitCode = 1;
  });
}
module.exports = { Telemetry, readCsv, generateDemo, readGqrx };
