
#include <Arduino.h>
#include <WiFi.h>
#include <WebServer.h>
#include <DHT.h>
#include <ESP32Servo.h>


const char* ssid = "CONTROL_PID";
const char* password = "12345678";

WebServer server(80);


#define DHT_PIN 4
#define DHT_TYPE DHT11
#define SERVO_PIN 5

DHT dht(DHT_PIN, DHT_TYPE);
Servo servo;


const int SERVO_MIN = 0;
const int SERVO_MAX = 180;

int anguloActual = 0;
int anguloObjetivo = 0;


float temperatura = 0;
float humedad = 0;
float setpoint = 40.0;

bool sensorValido = false;
bool modoAutomatico = false;


float Kp = 5.0;
float Ki = 0.05;
float Kd = 0.0;


float error = 0;
float P = 0;
float I = 0;
float D = 0;
float salidaPID = 0;

float temperaturaAnterior = 0;
float derivadaFiltrada = 0;

bool primeraLectura = true;


unsigned long tiempoSensor = 0;
unsigned long tiempoServo = 0;
unsigned long ultimaLecturaPID = 0;

const unsigned long INTERVALO_SENSOR = 2000;
const unsigned long INTERVALO_SERVO = 10;


float limitar(float valor, float minimo, float maximo) {
  return constrain(valor, minimo, maximo);
}


int convertirAngulo(float salida) {

  salida = limitar(salida, 0, 100);

  return round(
    SERVO_MIN +
    (salida / 100.0) * (SERVO_MAX - SERVO_MIN)
  );
}


void calcularPID(float dt) {

  error = setpoint - temperatura;

  P = Kp * error;

  float derivada = 0;

  if (!primeraLectura && dt > 0) {
    derivada =
      -(temperatura - temperaturaAnterior) / dt;
  }

  const float alpha = 0.25;

  derivadaFiltrada =
    alpha * derivada +
    (1.0 - alpha) * derivadaFiltrada;

  D = Kd * derivadaFiltrada;

  float integralPropuesta =
    limitar(I + Ki * error * dt, -100, 100);

  float salidaPropuesta =
    P + integralPropuesta + D;

  
  if (!((salidaPropuesta > 100 && error > 0) ||
        (salidaPropuesta < 0 && error < 0))) {

    I = integralPropuesta;
  }

  salidaPID = limitar(P + I + D, 0, 100);

  temperaturaAnterior = temperatura;
  primeraLectura = false;

  anguloObjetivo = convertirAngulo(salidaPID);
}


void leerSensor() {

  float nuevaTemperatura = dht.readTemperature();
  float nuevaHumedad = dht.readHumidity();

  if (isnan(nuevaTemperatura) || isnan(nuevaHumedad)) {

    sensorValido = false;

    salidaPID = 0;
    P = 0;
    I = 0;
    D = 0;

    anguloObjetivo = SERVO_MIN;

    primeraLectura = true;
    derivadaFiltrada = 0;
    ultimaLecturaPID = 0;

    return;
  }

  temperatura = nuevaTemperatura;
  humedad = nuevaHumedad;

  sensorValido = true;

  if (modoAutomatico) {

    unsigned long ahora = millis();

    float dt = ultimaLecturaPID == 0
      ? INTERVALO_SENSOR / 1000.0
      : (ahora - ultimaLecturaPID) / 1000.0;

    ultimaLecturaPID = ahora;

    calcularPID(dt);

  } else {

    error = setpoint - temperatura;

    P = 0;
    I = 0;
    D = 0;

    salidaPID = 0;

    anguloObjetivo = SERVO_MIN;
    primeraLectura = true;
  }
}


void moverServo() {

  if (millis() - tiempoServo >= INTERVALO_SERVO) {

    tiempoServo = millis();

    if (anguloActual < anguloObjetivo) {

      anguloActual++;
      servo.write(anguloActual);

    } else if (anguloActual > anguloObjetivo) {

      anguloActual--;
      servo.write(anguloActual);
    }
  }
}


const char pagina[] PROGMEM = R"rawliteral(
<!DOCTYPE html>
<html lang="es">

<head>
<meta charset="UTF-8">
<meta name="viewport" content="width=device-width, initial-scale=1">

<title>Control PID ESP32</title>

<style>

* {
  box-sizing: border-box;
}

body {
  margin: 0;
  padding: 15px;
  background: #101827;
  color: white;
  font-family: Arial, sans-serif;
}

.container {
  max-width: 650px;
  margin: auto;
}

h1 {
  text-align: center;
  color: #38bdf8;
}

.subtitulo {
  text-align: center;
  color: #94a3b8;
}

.card {
  background: #1e293b;
  padding: 18px;
  border-radius: 15px;
  margin: 14px 0;
}

.grid {
  display: grid;
  grid-template-columns: 1fr 1fr;
  gap: 12px;
}

.dato {
  background: #263449;
  padding: 15px;
  border-radius: 12px;
}

.nombre {
  color: #94a3b8;
  font-size: 13px;
}

.valor {
  font-size: 27px;
  font-weight: bold;
  margin-top: 8px;
}

input[type=number] {
  width: 100%;
  padding: 12px;
  margin-top: 8px;
  border-radius: 8px;
  border: none;
  font-size: 17px;
  background: #334155;
  color: white;
}

button {
  width: 100%;
  padding: 14px;
  border: none;
  border-radius: 10px;
  font-size: 16px;
  font-weight: bold;
  margin-top: 10px;
  cursor: pointer;
}

.iniciar {
  background: #16a34a;
  color: white;
}

.detener {
  background: #dc2626;
  color: white;
}

.guardar {
  background: #0284c7;
  color: white;
}

.estado {
  text-align: center;
  font-weight: bold;
  padding: 12px;
  background: #263449;
  border-radius: 10px;
}

canvas {
  width: 100%;
  height: 220px;
  background: #263449;
  border-radius: 10px;
}

label {
  display: block;
  margin-top: 15px;
  color: #cbd5e1;
}

small {
  color: #94a3b8;
}

</style>
</head>

<body>

<div class="container">

<h1>CONTROL PID</h1>

<p class="subtitulo">
ESP32 + DHT11 + SERVO
</p>

<div class="estado" id="estado">
CONECTANDO...
</div>

<div class="card">

<h3>MONITOREO</h3>

<div class="grid">

<div class="dato">
<div class="nombre">Temperatura actual</div>
<div class="valor" id="temp">-- °C</div>
</div>

<div class="dato">
<div class="nombre">Temperatura deseada</div>
<div class="valor" id="spActual">40 °C</div>
</div>

<div class="dato">
<div class="nombre">Humedad</div>
<div class="valor" id="hum">-- %</div>
</div>

<div class="dato">
<div class="nombre">Angulo del servo</div>
<div class="valor" id="servo">0°</div>
</div>

</div>
</div>

<div class="card">

<h3>PARAMETROS PID</h3>

<label>Temperatura deseada (°C)</label>

<input type="number" id="sp"
min="0" max="100" step="0.1" value="40">

<label>Kp</label>

<input type="number" id="kp"
min="0" max="100" step="0.01" value="5">

<label>Ki</label>

<input type="number" id="ki"
min="0" max="20" step="0.001" value="0.05">

<label>Kd</label>

<input type="number" id="kd"
min="0" max="100" step="0.01" value="0">

<button class="guardar" onclick="guardar()">
GUARDAR PARAMETROS
</button>

<small id="mensaje"></small>

</div>

<div class="card">

<h3>GRAFICA DE TEMPERATURA</h3>

<canvas id="grafica"></canvas>

</div>

<div class="card">

<h3>CONTROL DEL SISTEMA</h3>

<button class="iniciar" onclick="accion('start')">
INICIAR CONTROL PID
</button>

<button class="detener" onclick="accion('stop')">
DETENER CONTROL PID
</button>

</div>

<div class="card">

<h3>DATOS DEL PID</h3>

<div class="grid">

<div class="dato">
<div class="nombre">Error</div>
<div class="valor" id="error">--</div>
</div>

<div class="dato">
<div class="nombre">Salida PID</div>
<div class="valor" id="salida">-- %</div>
</div>

</div>
</div>

</div>

<script>

let historial = [];
let ultimaActualizacion = 0;

async function actualizar() {

  try {

    const respuesta = await fetch('/data');
    const d = await respuesta.json();

    document.getElementById('temp').textContent =
      d.valido ? d.temp.toFixed(1) + ' °C' : 'ERROR';

    document.getElementById('hum').textContent =
      d.valido ? d.hum.toFixed(1) + ' %' : '--';

    document.getElementById('spActual').textContent =
      d.sp.toFixed(1) + ' °C';

    document.getElementById('servo').textContent =
      d.servo + '°';

    document.getElementById('error').textContent =
      d.error.toFixed(2);

    document.getElementById('salida').textContent =
      d.salida.toFixed(1) + ' %';

    document.getElementById('estado').textContent =
      !d.valido ? 'ERROR DEL SENSOR' :
      d.auto ? 'CONTROL AUTOMATICO ACTIVO' :
      'CONTROL DETENIDO';

    document.getElementById('estado').style.color =
      !d.valido ? '#f87171' :
      d.auto ? '#4ade80' : '#fbbf24';

    if (d.valido) {

      if (Date.now() - ultimaActualizacion >= 1900) {

        historial.push({
          temp: d.temp,
          sp: d.sp
        });

        if (historial.length > 60) {
          historial.shift();
        }

        ultimaActualizacion = Date.now();

        dibujarGrafica();
      }
    }

  } catch(e) {

    document.getElementById('estado').textContent =
      'SIN CONEXION CON ESP32';
  }
}

async function guardar() {

  const sp = document.getElementById('sp').value;
  const kp = document.getElementById('kp').value;
  const ki = document.getElementById('ki').value;
  const kd = document.getElementById('kd').value;

  if ([sp,kp,ki,kd].some(v =>
      v.trim() === '' || !Number.isFinite(Number(v)))) {

    document.getElementById('mensaje').textContent =
      'Introduce valores numericos validos';

    return;
  }

  const valores = {
    sp: Number(sp),
    kp: Number(kp),
    ki: Number(ki),
    kd: Number(kd)
  };

  if (valores.sp < 0 || valores.sp > 100 ||
      valores.kp < 0 || valores.kp > 100 ||
      valores.ki < 0 || valores.ki > 20 ||
      valores.kd < 0 || valores.kd > 100) {

    document.getElementById('mensaje').textContent =
      'Valores fuera de los limites permitidos';

    return;
  }

  try {

    const r = await fetch('/set', {
      method: 'POST',
      headers: {'Content-Type':'application/json'},
      body: JSON.stringify(valores)
    });

    const d = await r.json();

    document.getElementById('mensaje').textContent =
      d.ok ? 'Parametros guardados correctamente' :
      'No se pudieron guardar';

    actualizar();

  } catch(e) {

    document.getElementById('mensaje').textContent =
      'Error de comunicacion';
  }
}

async function accion(tipo) {

  try {

    const r = await fetch('/' + tipo, {
      method: 'POST'
    });

    if (!r.ok) throw new Error('Error');

    actualizar();

  } catch(e) {

    document.getElementById('mensaje').textContent =
      'Error de comunicacion';
  }
}

function dibujarGrafica() {

  const canvas = document.getElementById('grafica');
  const ctx = canvas.getContext('2d');

  const ancho = canvas.clientWidth;
  const alto = canvas.clientHeight;

  const escala = window.devicePixelRatio || 1;

  canvas.width = ancho * escala;
  canvas.height = alto * escala;

  ctx.scale(escala, escala);

  ctx.clearRect(0, 0, ancho, alto);

  if (historial.length === 0) return;

  const valores = historial.flatMap(x => [x.temp, x.sp]);

  let minimo = Math.min(0, ...valores);
  let maximo = Math.max(50, ...valores);

  if (maximo === minimo) maximo = minimo + 1;

  const margen = 15;

  function x(i) {
    return margen +
      i * (ancho - 2*margen) /
      Math.max(1, historial.length - 1);
  }

  function y(v) {
    return alto - margen -
      (v - minimo) * (alto - 2*margen) /
      (maximo - minimo);
  }

  ctx.strokeStyle = '#475569';
  ctx.lineWidth = 1;

  for (let i = 0; i < 5; i++) {

    let yy = margen + i * (alto-2*margen)/4;

    ctx.beginPath();
    ctx.moveTo(margen, yy);
    ctx.lineTo(ancho-margen, yy);
    ctx.stroke();
  }

  function linea(prop, color) {

    if (historial.length < 1) return;

    ctx.beginPath();
    ctx.strokeStyle = color;
    ctx.lineWidth = 2.5;

    historial.forEach((p, i) => {

      if (i === 0) {
        ctx.moveTo(x(i), y(p[prop]));
      } else {
        ctx.lineTo(x(i), y(p[prop]));
      }

    });

    ctx.stroke();
  }

  linea('temp', '#38bdf8');
  linea('sp', '#f59e0b');
}

window.addEventListener('resize', dibujarGrafica);

actualizar();

setInterval(actualizar, 1000);

</script>

</body>
</html>
)rawliteral";


void enviarDatosWeb() {

  String json = "{";

  json += "\"temp\":" + String(sensorValido ? temperatura : 0, 2) + ",";
  json += "\"hum\":" + String(sensorValido ? humedad : 0, 2) + ",";
  json += "\"sp\":" + String(setpoint, 2) + ",";
  json += "\"kp\":" + String(Kp, 3) + ",";
  json += "\"ki\":" + String(Ki, 3) + ",";
  json += "\"kd\":" + String(Kd, 3) + ",";
  json += "\"error\":" + String(error, 2) + ",";
  json += "\"salida\":" + String(salidaPID, 2) + ",";
  json += "\"servo\":" + String(anguloActual) + ",";
  json += "\"auto\":";
  json += (modoAutomatico ? "true" : "false");
  json += ",";
  json += "\"valido\":";
  json += (sensorValido ? "true" : "false");

  json += "}";

  server.send(200, "application/json", json);
}


void guardarParametros() {

  if (!server.hasArg("plain")) {

    server.send(400, "application/json", "{\"ok\":false}");
    return;
  }

  String cuerpo = server.arg("plain");

  float nuevoSP, nuevoKP, nuevoKI, nuevoKD;

  if (sscanf(cuerpo.c_str(),
      "{\"sp\":%f,\"kp\":%f,\"ki\":%f,\"kd\":%f}",
      &nuevoSP, &nuevoKP, &nuevoKI, &nuevoKD) != 4) {

    server.send(400, "application/json", "{\"ok\":false}");
    return;
  }

  if (!isfinite(nuevoSP) || !isfinite(nuevoKP) ||
      !isfinite(nuevoKI) || !isfinite(nuevoKD) ||
      nuevoSP < 0 || nuevoSP > 100 ||
      nuevoKP < 0 || nuevoKP > 100 ||
      nuevoKI < 0 || nuevoKI > 20 ||
      nuevoKD < 0 || nuevoKD > 100) {

    server.send(400, "application/json", "{\"ok\":false}");
    return;
  }

  setpoint = nuevoSP;
  Kp = nuevoKP;
  Ki = nuevoKI;
  Kd = nuevoKD;

  I = 0;
  D = 0;
  derivadaFiltrada = 0;
  primeraLectura = true;
  ultimaLecturaPID = 0;

  server.send(200, "application/json", "{\"ok\":true}");
}


void iniciarPID() {

  if (!sensorValido) {

    server.send(409, "text/plain", "Sensor no disponible");
    return;
  }

  modoAutomatico = true;

  I = 0;
  D = 0;
  derivadaFiltrada = 0;
  primeraLectura = true;
  ultimaLecturaPID = 0;

  calcularPID(INTERVALO_SENSOR / 1000.0);

  server.send(200, "text/plain", "PID iniciado");
}


void detenerPID() {

  modoAutomatico = false;

  P = 0;
  I = 0;
  D = 0;

  salidaPID = 0;
  anguloObjetivo = SERVO_MIN;

  primeraLectura = true;
  derivadaFiltrada = 0;
  ultimaLecturaPID = 0;

  server.send(200, "text/plain", "PID detenido");
}


void configurarServidor() {

  server.on("/", HTTP_GET, []() {

    server.send_P(200, "text/html", pagina);

  });

  server.on("/data", HTTP_GET, enviarDatosWeb);

  server.on("/set", HTTP_POST, guardarParametros);

  server.on("/start", HTTP_POST, iniciarPID);

  server.on("/stop", HTTP_POST, detenerPID);

  server.onNotFound([]() {

    server.send(404, "text/plain", "No encontrado");

  });

  server.begin();

  Serial.println("Servidor web iniciado");
}


void setup() {

  Serial.begin(115200);

  dht.begin();

  servo.setPeriodHertz(50);

  servo.attach(SERVO_PIN, 500, 2400);

  anguloActual = SERVO_MIN;
  anguloObjetivo = SERVO_MIN;

  servo.write(SERVO_MIN);

  delay(500);

  
  WiFi.mode(WIFI_AP);

  WiFi.softAP(ssid, password);

  Serial.println();
  Serial.println("==========================");
  Serial.println("CONTROL PID ESP32");
  Serial.println("==========================");

  Serial.print("Red WiFi: ");
  Serial.println(ssid);

  Serial.print("Contrasena: ");
  Serial.println(password);

  Serial.print("Direccion IP: ");
  Serial.println(WiFi.softAPIP());

  configurarServidor();

  tiempoSensor = millis();
  tiempoServo = millis();

  Serial.println("Sistema listo");
}


void loop() {

  server.handleClient();

  if (millis() - tiempoSensor >= INTERVALO_SENSOR) {

    tiempoSensor = millis();

    leerSensor();
  }

  moverServo();
}
