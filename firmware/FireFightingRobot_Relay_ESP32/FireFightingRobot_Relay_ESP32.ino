/*
  ==============================================================
  โปรเจกต์: หุ่นยนต์กู้ภัยดับเพลิงอัจฉริยะ (ESP32 Full Manual Control Console)
  เวอร์ชัน: 100% Manual Control + Smart Telemetry Radar Dashboard
  ==============================================================
*/

#include <WiFi.h>
#include <WebServer.h>
#include <DNSServer.h>
#include <ESP32Servo.h>
#include "esp32-hal-cpu.h"

// -------------------------------------------------------------
// 1. กำหนดขาพิน
// -------------------------------------------------------------
const int PIN_RELAY_DRIVE = 18;  // K1 คุมมอเตอร์ล้อ 4WD (Active LOW)
const int PIN_RELAY_PUMP  = 19;  // K2 คุมปั๊มน้ำดับเพลิง (Active LOW)

#define RELAY_ON  LOW
#define RELAY_OFF HIGH

const int PIN_FLAME_LEFT   = 35; // เซนเซอร์เปลวไฟ ซ้าย
const int PIN_FLAME_CENTER = 32; // เซนเซอร์เปลวไฟ กลาง
const int PIN_FLAME_RIGHT  = 33; // เซนเซอร์เปลวไฟ ขวา

const int PIN_MQ_SENSOR    = 34; // เซนเซอร์แก๊ส/ควัน Analog ADC1
const int PIN_TRIG         = 25; // HC-SR04 อัลตราโซนิก Trig
const int PIN_ECHO         = 26; // HC-SR04 อัลตราโซนิก Echo
const int PIN_SERVO        = 13; // SG90 เซอร์โวหัวฉีด

// -------------------------------------------------------------
// 2. Wi-Fi & Web Server & DNS Captive Portal
// -------------------------------------------------------------
const char ssid[] = "FireRobot-WiFi";
const char pass[] = "12345678";

const byte DNS_PORT = 53;
DNSServer dnsServer;

WebServer server(80);
Servo nozzleServo;

// สถานะการทำงานโหมด Manual 100%
bool driveRunning       = false;   // สวิตช์เดินหน้า
bool pumpRunning        = false;   // สวิตช์ปั๊มน้ำ
unsigned long pumpPulseEndTime = 0;// ตัวจับเวลาฉีดน้ำสั้น

int servoPos = 90; // มุมหัวฉีดตรรกะปัจจุบัน (90° = หน้าตรง, 45° = ซ้าย, 135° = ขวา)

// ตัวแปรแคชเซนเซอร์แบบ Time-Sliced ประหยัดไฟและไม่หน่วงระบบ
unsigned long lastSonarTime = 0;
long cachedDistance = 999;

unsigned long lastMQTime = 0;
int cachedMQ = 0;

// -------------------------------------------------------------
// 3. ฟังก์ชันฮาร์ดแวร์
// -------------------------------------------------------------
long getDistanceCM() {
  unsigned long now = millis();
  if (now - lastSonarTime > 80) {
    lastSonarTime = now;
    digitalWrite(PIN_TRIG, LOW);
    delayMicroseconds(2);
    digitalWrite(PIN_TRIG, HIGH);
    delayMicroseconds(10);
    digitalWrite(PIN_TRIG, LOW);
    long duration = pulseIn(PIN_ECHO, HIGH, 12000); // 12ms timeout (~200 cm)
    
    // กรองคลื่นสะท้อนหลอก (< 4cm หรือ 0)
    if (duration == 0 || duration < 240) {
      cachedDistance = 999;
    } else {
      cachedDistance = duration * 0.034 / 2;
    }
  }
  return cachedDistance;
}

int getMQValue() {
  unsigned long now = millis();
  if (now - lastMQTime > 500) {
    lastMQTime = now;
    cachedMQ = analogRead(PIN_MQ_SENSOR);
  }
  return cachedMQ;
}

void stopMotors() {
  digitalWrite(PIN_RELAY_DRIVE, RELAY_OFF);
}

void forward() {
  digitalWrite(PIN_RELAY_DRIVE, RELAY_ON);
}

void applyPumpHardware(bool on) {
  digitalWrite(PIN_RELAY_PUMP, on ? RELAY_ON : RELAY_OFF);
  digitalWrite(2, on ? HIGH : LOW);
}

void setServoAngle(int angle) {
  servoPos = constrain(angle, 30, 150);
  // กลับทิศทางเซอร์โว (180 - servoPos) ให้สอดคล้องกับการติดตั้งหัวฉีดทางกายภาพ
  int physicalAngle = 180 - servoPos;
  nozzleServo.write(physicalAngle);
}

// -------------------------------------------------------------
// 4. หน้าเว็บ Web UI Console แบบ Manual Control 100% สวยงาม ใช้งานง่าย
// -------------------------------------------------------------
const char HTML_PAGE[] PROGMEM = R"rawliteral(
<!DOCTYPE html>
<html lang="th">
<head>
  <meta charset="UTF-8">
  <meta name="viewport" content="width=device-width, initial-scale=1.0, user-scalable=no">
  <title>Firefighting Robot - Manual Console</title>
  <style>
    * { box-sizing: border-box; }
    body { font-family: -apple-system, BlinkMacSystemFont, 'Segoe UI', Roboto, sans-serif; background: #0b132b; color: #f8fafc; text-align: center; margin: 0; padding: 12px; }
    h1 { color: #f87171; font-size: 20px; margin: 4px 0 2px 0; }
    .subtitle { color: #94a3b8; font-size: 12px; margin-bottom: 10px; }
    .card { background: #1c2541; border-radius: 14px; padding: 12px; max-width: 380px; margin: 8px auto; box-shadow: 0 4px 14px rgba(0,0,0,0.35); border: 1px solid #3a506b; }
    .row { display: flex; justify-content: space-between; align-items: center; margin-bottom: 8px; font-weight: bold; font-size: 14px; }
    .badge { padding: 4px 10px; border-radius: 10px; font-size: 12px; }
    .badge-off { background: #475569; color: #cbd5e1; }
    .badge-on  { background: #10b981; color: #022c22; font-weight: bold; }
    .badge-warn{ background: #f59e0b; color: #451a03; font-weight: bold; }
    .badge-danger{ background: #ef4444; color: #ffffff; font-weight: bold; animation: pulse 0.8s infinite; }
    @keyframes pulse { 50% { opacity: 0.5; } }
    .btn { width: 100%; font-size: 16px; font-weight: bold; padding: 13px; border: none; border-radius: 10px; margin: 4px 0; cursor: pointer; transition: transform 0.08s, opacity 0.08s; user-select: none; }
    .btn:active { transform: scale(0.97); opacity: 0.85; }
    .btn-green  { background: #10b981; color: #022c22; }
    .btn-red    { background: #ef4444; color: #ffffff; }
    .btn-blue   { background: #3b82f6; color: #ffffff; }
    .btn-purple { background: #8b5cf6; color: #ffffff; padding: 11px 6px; font-size: 14px; border-radius: 8px; }
    .btn-stop-all { background: #dc2626; color: #fff; font-size: 17px; padding: 14px; border: 2px solid #fca5a5; }
    .flame-banner { background: #7f1d1d; border: 2px solid #ef4444; border-radius: 10px; padding: 10px; margin: 8px 0; font-size: 14px; font-weight: bold; color: #fecaca; display: none; animation: pulse 1s infinite; }
    .sensor-box { display: grid; grid-template-columns: 1fr 1fr 1fr; gap: 6px; margin: 8px 0; }
    .sensor-item { background: #0b132b; padding: 8px 4px; border-radius: 8px; border: 1px solid #3a506b; font-size: 13px; }
    .dir-grid { display: grid; grid-template-columns: 1fr 1fr 1fr; gap: 6px; margin: 8px 0; }
    .slider { width: 100%; height: 8px; border-radius: 5px; background: #334155; outline: none; margin: 10px 0; }
  </style>
</head>
<body>
  <h1>🚒 หุ่นยนต์ดับเพลิง 4WD</h1>
  <div class="subtitle">🎮 โหมดควบคุมด้วยมือ 100% (Manual Control)</div>

  <!-- แบนเนอร์เตือนเมื่อเซนเซอร์ตรวจพบเปลวไฟ -->
  <div id="flame-alert" class="flame-banner">
    🔥 ตรวจพบเปลวไฟ! กรุณาเล็งหัวฉีดและกดยิงน้ำ
  </div>

  <!-- 1. ส่วนควบคุมการขับเคลื่อนล้อ (Drive) -->
  <div class="card">
    <div class="row">
      <span>🚗 ควบคุมการเคลื่อนที่ (4WD Drive)</span>
      <span id="badge-drive" class="badge badge-off">จอดนิ่ง</span>
    </div>
    <button id="btn-drive" class="btn btn-green" onclick="toggleDrive()">▶️ กดเปิดให้รถวิ่งเดินหน้า (DRIVE ON)</button>
  </div>

  <!-- 2. ส่วนควบคุมทิศทางหัวฉีดดับเพลิง (Servo Nozzle) -->
  <div class="card">
    <div class="row">
      <span>🎯 ทิศทางหัวฉีดดับเพลิง (Servo Aim)</span>
      <span id="badge-servo" class="badge badge-on">ตรง (90°)</span>
    </div>
    <div class="dir-grid">
      <button class="btn btn-purple" onclick="sendCmd('servo_left')">↖️ หันซ้าย (45°)</button>
      <button class="btn btn-purple" onclick="sendCmd('servo_center')">⬆️ หันตรง (90°)</button>
      <button class="btn btn-purple" onclick="sendCmd('servo_right')">↗️ หันขวา (135°)</button>
    </div>
    <div style="font-size: 12px; color: #94a3b8; text-align: left; margin-top: 6px;">
      ปรับองศาละเอียด: <b id="angle-disp" style="color:#a78bfa;">90°</b>
    </div>
    <input type="range" min="30" max="150" value="90" class="slider" id="servo-slider" oninput="onSliderMove(this.value)">
    <button class="btn" style="background:#4338ca; color:#e0e7ff; font-size:13px; padding:9px; margin-top:4px;" onclick="sendCmd('aim_flame')">🎯 กดปุ่มนี้เพื่อหันหัวฉีดหาไฟอัตโนมัติ (Aim Assist)</button>
  </div>

  <!-- 3. ส่วนควบคุมระบบปั๊มน้ำดับเพลิง (Pump) -->
  <div class="card">
    <div class="row">
      <span>💧 ปั๊มน้ำดับเพลิง (Water Pump K2)</span>
      <span id="badge-pump" class="badge badge-off">ปิดอยู่</span>
    </div>
    <button id="btn-pump" class="btn btn-blue" onclick="togglePump()">💧 เปิดปั๊มน้ำ (PUMP ON)</button>
    <button class="btn" style="background:#334155; color:#cbd5e1; font-size:13px; padding:10px;" onclick="sendCmd('pulse_pump')">⏱️ ทดสอบฉีดน้ำสั้น (2 วินาที)</button>
  </div>

  <!-- 4. ปุ่มหยุดฉุกเฉินทุกอย่าง (Emergency Stop) -->
  <div class="card" style="padding: 8px;">
    <button class="btn btn-stop-all" onclick="sendCmd('stop_all')">🛑 สั่งหยุดทุกอย่างทันที (ALL STOP)</button>
  </div>

  <!-- 5. หน้าปัดตรวจวัดเซนเซอร์อัจฉริยะ (Smart Telemetry Dashboard) -->
  <div class="card" style="font-size: 13px;">
    <div style="font-weight: bold; color: #38bdf8; margin-bottom: 6px; text-align: left;">📡 หน้าปัดเรดาร์เซนเซอร์สด (Live Telemetry)</div>
    
    <div style="font-size: 12px; color: #94a3b8; text-align: left; margin-bottom: 4px;">เรดาร์ตรวจจับเปลวไฟ (3 ทิศทาง):</div>
    <div class="sensor-box">
      <div class="sensor-item">ซ้าย: <b id="fl" style="color:#10b981;">ปกติ</b></div>
      <div class="sensor-item">กลาง: <b id="fc" style="color:#10b981;">ปกติ</b></div>
      <div class="sensor-item">ขวา: <b id="fr" style="color:#10b981;">ปกติ</b></div>
    </div>

    <div style="display:flex; justify-content:space-between; margin-top:8px; padding:8px; background:#0b132b; border-radius:8px; border:1px solid #3a506b;">
      <div style="text-align: left;">
        <div>📏 ระยะวัตถุหน้ารถ:</div>
        <b id="dist" style="color:#38bdf8; font-size:16px;">-- cm</b>
        <div id="dist-hint" style="font-size:11px; color:#10b981;">ปลอดภัย</div>
      </div>
      <div style="text-align: right;">
        <div>💨 เซนเซอร์ควัน/แก๊ส:</div>
        <b id="mq" style="color:#f59e0b; font-size:16px;">0</b>
        <div id="mq-hint" style="font-size:11px; color:#10b981;">อากาศปกติ</div>
      </div>
    </div>
  </div>

  <script>
    let isFetching = false;
    let isUserDraggingSlider = false;
    let currentDrive = false;
    let currentPump  = false;

    function toggleDrive() {
      sendCmd(currentDrive ? 'drive_off' : 'drive_on');
    }

    function togglePump() {
      sendCmd(currentPump ? 'pump_off' : 'pump_on');
    }

    function sendCmd(action) {
      fetch('/api?cmd=' + action, { cache: 'no-cache' })
        .then(r => r.json())
        .then(data => updateUI(data))
        .catch(() => {});
    }

    function onSliderMove(val) {
      isUserDraggingSlider = true;
      document.getElementById('angle-disp').innerText = val + '°';
      fetch('/api?cmd=servo_angle&val=' + val, { cache: 'no-cache' })
        .then(r => r.json())
        .then(data => updateUI(data))
        .catch(()=>{});
      setTimeout(() => { isUserDraggingSlider = false; }, 600);
    }

    function updateUI(d) {
      currentDrive = d.drive;
      currentPump  = d.pump;

      // 1. Drive
      const bD = document.getElementById('btn-drive');
      const badgeD = document.getElementById('badge-drive');
      if (d.drive) {
        badgeD.innerText = 'กำลังวิ่งเดินหน้า';
        badgeD.className = 'badge badge-on';
        bD.innerText = '⏹️ ปิดสวิตช์หยุดรถ (STOP)';
        bD.className = 'btn btn-red';
      } else {
        badgeD.innerText = 'จอดนิ่ง';
        badgeD.className = 'badge badge-off';
        bD.innerText = '▶️ เปิดให้รถเดินหน้า (DRIVE ON)';
        bD.className = 'btn btn-green';
      }

      // 2. Pump
      const bP = document.getElementById('btn-pump');
      const badgeP = document.getElementById('badge-pump');
      if (d.pump) {
        badgeP.innerText = '💦 กำลังฉีดพ่นน้ำ!';
        badgeP.className = 'badge badge-on';
        bP.innerText = '🛑 ปิดปั๊มน้ำ (PUMP OFF)';
        bP.className = 'btn btn-red';
      } else {
        badgeP.innerText = 'ปั๊มปิด';
        badgeP.className = 'badge badge-off';
        bP.innerText = '💧 เปิดปั๊มน้ำ (PUMP ON)';
        bP.className = 'btn btn-blue';
      }

      // 3. Servo Angle Display
      const badgeS = document.getElementById('badge-servo');
      let dirTxt = 'ตรง (' + d.servoAngle + '°)';
      if (d.servoAngle < 75) dirTxt = 'ซ้าย (' + d.servoAngle + '°)';
      else if (d.servoAngle > 105) dirTxt = 'ขวา (' + d.servoAngle + '°)';
      badgeS.innerText = dirTxt;

      if (!isUserDraggingSlider) {
        document.getElementById('servo-slider').value = d.servoAngle;
        document.getElementById('angle-disp').innerText = d.servoAngle + '°';
      }

      // 4. Flame Radar & Alert Banner
      const alertBox = document.getElementById('flame-alert');
      const hasFlame = (d.flameL || d.flameC || d.flameR);
      if (hasFlame) {
        let txt = '🔥 ตรวจพบเปลวไฟทาง: ';
        if (d.flameL) txt += '[ซ้าย] ';
        if (d.flameC) txt += '[กลาง] ';
        if (d.flameR) txt += '[ขวา] ';
        alertBox.innerText = txt + ' (เล็งหัวฉีดแล้วกดยิงน้ำได้เลย)';
        alertBox.style.display = 'block';
      } else {
        alertBox.style.display = 'none';
      }

      document.getElementById('fl').innerText = d.flameL ? '🔥 เจอไฟ' : 'ปกติ';
      document.getElementById('fl').style.color = d.flameL ? '#f87171' : '#10b981';
      document.getElementById('fc').innerText = d.flameC ? '🔥 เจอไฟ' : 'ปกติ';
      document.getElementById('fc').style.color = d.flameC ? '#f87171' : '#10b981';
      document.getElementById('fr').innerText = d.flameR ? '🔥 เจอไฟ' : 'ปกติ';
      document.getElementById('fr').style.color = d.flameR ? '#f87171' : '#10b981';

      // 5. Distance Telemetry
      const distEl = document.getElementById('dist');
      const distHint = document.getElementById('dist-hint');
      if (d.dist > 250) {
        distEl.innerText = '>250 cm';
        distHint.innerText = 'ทางโล่ง ปลอดภัย';
        distHint.style.color = '#10b981';
      } else {
        distEl.innerText = d.dist + ' cm';
        if (d.dist < 12) {
          distHint.innerText = '⚠️ ประชิดวัตถุมาก (ระวังชน)';
          distHint.style.color = '#ef4444';
        } else if (d.dist <= 25) {
          distHint.innerText = '🎯 ระยะประชิด (เหมาะแก่การฉีดน้ำ)';
          distHint.style.color = '#38bdf8';
        } else {
          distHint.innerText = 'ทางโล่ง ปลอดภัย';
          distHint.style.color = '#10b981';
        }
      }

      // 6. MQ Smoke Telemetry
      const mqEl = document.getElementById('mq');
      const mqHint = document.getElementById('mq-hint');
      mqEl.innerText = d.mq;
      if (d.mq > 1200) {
        mqHint.innerText = '🚨 ตรวจพบควันหนาแน่น!';
        mqHint.style.color = '#ef4444';
      } else if (d.mq > 500) {
        mqHint.innerText = '⚠️ เริ่มมีควัน/แก๊ส';
        mqHint.style.color = '#f59e0b';
      } else {
        mqHint.innerText = 'อากาศปกติ';
        mqHint.style.color = '#10b981';
      }
    }

    function fetchStatus() {
      if (document.hidden) return;
      if (isFetching) return;
      isFetching = true;

      const controller = new AbortController();
      const timeoutId = setTimeout(() => controller.abort(), 1200);

      fetch('/status', { signal: controller.signal, cache: 'no-cache' })
        .then(r => r.json())
        .then(data => {
          clearTimeout(timeoutId);
          updateUI(data);
          isFetching = false;
        })
        .catch(() => {
          clearTimeout(timeoutId);
          isFetching = false;
        });
    }

    setInterval(fetchStatus, 1200);
  </script>
</body>
</html>
)rawliteral";

// -------------------------------------------------------------
// 5. Web Server Handlers (ตอบกลับสถานะ JSON แบบฉับไว)
// -------------------------------------------------------------
void sendStatusJson() {
  server.sendHeader("Connection", "close");
  server.sendHeader("Cache-Control", "no-cache");

  bool fL = (digitalRead(PIN_FLAME_LEFT) == LOW);
  bool fC = (digitalRead(PIN_FLAME_CENTER) == LOW);
  bool fR = (digitalRead(PIN_FLAME_RIGHT) == LOW);
  int mqVal = getMQValue();
  long dist = getDistanceCM();

  bool isPumpOn = pumpRunning || (pumpPulseEndTime > 0 && millis() < pumpPulseEndTime);

  String json = "{";
  json += "\"drive\":" + String(driveRunning ? "true" : "false") + ",";
  json += "\"pump\":" + String(isPumpOn ? "true" : "false") + ",";
  json += "\"servoAngle\":" + String(servoPos) + ",";
  json += "\"flameL\":" + String(fL ? "true" : "false") + ",";
  json += "\"flameC\":" + String(fC ? "true" : "false") + ",";
  json += "\"flameR\":" + String(fR ? "true" : "false") + ",";
  json += "\"mq\":" + String(mqVal) + ",";
  json += "\"dist\":" + String(dist);
  json += "}";

  server.send(200, "application/json", json);
}

void handleRoot() {
  server.sendHeader("Connection", "close");
  server.send(200, "text/html", HTML_PAGE);
}

void handleAndroid204() {
  server.send(204, "text/plain", "");
}

void handleAppleSuccess() {
  server.send(200, "text/html", "<HTML><HEAD><TITLE>Success</TITLE></HEAD><BODY>Success</BODY></HTML>");
}

void handleNotFound() {
  server.send(404, "text/plain", "Not Found");
}

void handleApi() {
  if (server.hasArg("cmd")) {
    String cmd = server.arg("cmd");
    
    // คำสั่งขับเคลื่อน
    if (cmd == "drive_on") {
      driveRunning = true;
    }
    else if (cmd == "drive_off") {
      driveRunning = false;
      stopMotors();
    }
    else if (cmd == "toggle_drive") {
      driveRunning = !driveRunning;
      if (!driveRunning) stopMotors();
    }
    
    // คำสั่งปั๊มน้ำ
    else if (cmd == "pump_on") {
      pumpRunning = true;
      pumpPulseEndTime = 0;
    }
    else if (cmd == "pump_off") {
      pumpRunning = false;
      pumpPulseEndTime = 0;
      applyPumpHardware(false);
    }
    else if (cmd == "toggle_pump") {
      pumpRunning = !pumpRunning;
      pumpPulseEndTime = 0;
      if (!pumpRunning) applyPumpHardware(false);
    }
    else if (cmd == "pulse_pump") {
      pumpRunning = true;
      pumpPulseEndTime = millis() + 2000;
    }
    
    // คำสั่งทิศทางหัวฉีด
    else if (cmd == "servo_left") {
      setServoAngle(45);
    }
    else if (cmd == "servo_center") {
      setServoAngle(90);
    }
    else if (cmd == "servo_right") {
      setServoAngle(135);
    }
    else if (cmd == "servo_angle" && server.hasArg("val")) {
      setServoAngle(server.arg("val").toInt());
    }
    // ตัวช่วยเล็งหัวฉีดตามไฟ (Aim Assist)
    else if (cmd == "aim_flame") {
      bool fL = (digitalRead(PIN_FLAME_LEFT) == LOW);
      bool fC = (digitalRead(PIN_FLAME_CENTER) == LOW);
      bool fR = (digitalRead(PIN_FLAME_RIGHT) == LOW);
      if (fL && !fR && !fC) setServoAngle(45);
      else if (fR && !fL && !fC) setServoAngle(135);
      else if (fC) setServoAngle(90);
    }
    
    // หยุดฉุกเฉินทุกอย่าง
    else if (cmd == "stop_all") {
      driveRunning     = false;
      pumpRunning      = false;
      pumpPulseEndTime = 0;
      stopMotors();
      applyPumpHardware(false);
      setServoAngle(90);
    }
  }
  sendStatusJson();
}

void handleStatus() {
  sendStatusJson();
}

// -------------------------------------------------------------
// 6. SETUP
// -------------------------------------------------------------
void setup() {
  Serial.begin(115200);

  // 0. ลดความถี่ CPU เหลือ 80 MHz เพื่อลดอุณหภูมิและความร้อนสะสมลงเกิน 50%
  setCpuFrequencyMhz(80);

  // 1. ตั้งค่ารีเลย์
  digitalWrite(PIN_RELAY_DRIVE, RELAY_OFF);
  digitalWrite(PIN_RELAY_PUMP,  RELAY_OFF);
  pinMode(PIN_RELAY_DRIVE, OUTPUT);
  pinMode(PIN_RELAY_PUMP,  OUTPUT);
  stopMotors();
  applyPumpHardware(false);

  // 2. เซนเซอร์
  pinMode(PIN_FLAME_LEFT,   INPUT);
  pinMode(PIN_FLAME_CENTER, INPUT);
  pinMode(PIN_FLAME_RIGHT,  INPUT);
  pinMode(PIN_MQ_SENSOR,    INPUT);

  pinMode(PIN_TRIG, OUTPUT);
  pinMode(PIN_ECHO, INPUT);
  digitalWrite(PIN_TRIG, LOW);

  pinMode(2, OUTPUT);
  digitalWrite(2, LOW);

  // 3. เซอร์โว SG90
  ESP32PWM::allocateTimer(0);
  ESP32PWM::allocateTimer(1);
  ESP32PWM::allocateTimer(2);
  ESP32PWM::allocateTimer(3);
  nozzleServo.setPeriodHertz(50);
  nozzleServo.attach(PIN_SERVO, 500, 2400);
  setServoAngle(90); // หันตรงกลางเริ่มต้น

  // 4. Wi-Fi SoftAP พร้อมระบบระบายความร้อนและประหยัดกำลังไฟ
  WiFi.mode(WIFI_AP);
  WiFi.softAP(ssid, pass);
  delay(100);

  // ปรับกำลังส่งเป็น 17 dBm เพื่อป้องกันไอซีเรกูเลเตอร์ร้อนจัด
  WiFi.setTxPower(WIFI_POWER_17dBm);

  IPAddress IP = WiFi.softAPIP();

  // เริ่มต้น DNS Server ดักจับคำขอเช็กเน็ตจากมือถือ
  dnsServer.start(DNS_PORT, "*", IP);

  Serial.println("\n==========================================");
  Serial.println("  หุ่นยนต์ดับเพลิง (Full Manual Control Console)");
  Serial.print("  Wi-Fi SSID: "); Serial.println(ssid);
  Serial.print("  URL: http://"); Serial.println(IP);
  Serial.println("==========================================");

  // Web Server Routes
  server.on("/", handleRoot);
  server.on("/api", handleApi);
  server.on("/status", handleStatus);

  // Captive Portal Endpoints (Android, iOS, Windows)
  server.on("/generate_204", handleAndroid204);
  server.on("/gen_204", handleAndroid204);
  server.on("/hotspot-detect.html", handleAppleSuccess);
  server.on("/canonical.html", handleAndroid204);
  server.on("/connecttest.txt", handleAndroid204);
  server.onNotFound(handleNotFound);

  server.begin();
}

// -------------------------------------------------------------
// 7. LOOP
// -------------------------------------------------------------
void loop() {
  dnsServer.processNextRequest();
  server.handleClient();

  // ตัวจับเวลา Pulse ปั๊มน้ำ
  if (pumpPulseEndTime > 0 && millis() >= pumpPulseEndTime) {
    pumpPulseEndTime = 0;
    pumpRunning = false;
  }

  // คำสั่งผ่าน Serial Monitor
  if (Serial.available()) {
    char c = Serial.read();
    if (c == 'D' || c == 'd') {
      driveRunning = !driveRunning;
      if (!driveRunning) stopMotors();
    } else if (c == 'P' || c == 'p') {
      pumpRunning = !pumpRunning;
      pumpPulseEndTime = 0;
      if (!pumpRunning) applyPumpHardware(false);
    } else if (c == 'L' || c == 'l') {
      setServoAngle(45);
      Serial.println("[CMD] SERVO AIM LEFT");
    } else if (c == 'C' || c == 'c') {
      setServoAngle(90);
      Serial.println("[CMD] SERVO AIM CENTER");
    } else if (c == 'R' || c == 'r') {
      setServoAngle(135);
      Serial.println("[CMD] SERVO AIM RIGHT");
    } else if (c == 'S' || c == 's') {
      driveRunning     = false;
      pumpRunning      = false;
      pumpPulseEndTime = 0;
      stopMotors();
      applyPumpHardware(false);
      setServoAngle(90);
      Serial.println("[CMD] STOP ALL");
    }
  }

  // -----------------------------------------------------------
  // ระบบขับเคลื่อนล้อ (ควบคุมด้วยมือ 100%)
  // -----------------------------------------------------------
  if (driveRunning) {
    forward();
  } else {
    stopMotors();
  }

  // -----------------------------------------------------------
  // ระบบปั๊มน้ำ (ควบคุมด้วยมือ 100%)
  // -----------------------------------------------------------
  bool isPumpActive = pumpRunning || (pumpPulseEndTime > 0 && millis() < pumpPulseEndTime);
  applyPumpHardware(isPumpActive);

  // Telemetry สตรีมออกทาง Serial ทุก 1 วินาที
  static unsigned long lastDebug = 0;
  if (millis() - lastDebug > 1000) {
    lastDebug = millis();
    long d = getDistanceCM();
    int clients = WiFi.softAPgetStationNum();
    uint32_t freeMem = ESP.getFreeHeap();
    unsigned long upSec = millis() / 1000;
    Serial.printf("[TELEMETRY] Up:%lus | Heap:%u | Clients:%d | Drive:%d | Pump:%d | Servo:%d° | Dist:%ldcm\n",
                  upSec, freeMem, clients, driveRunning, pumpRunning, servoPos, d);
  }
}
