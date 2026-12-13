#include <ESP8266WiFi.h>
#include <ESP8266WebServer.h>
#include <Wire.h>
#include <LiquidCrystal_I2C.h>
#include <DHT.h>

#define DHT_PIN D5
#define DHT_TYPE DHT11
#define BUZZER_PIN D6

// 제출용 Wi-Fi 정보
const char* AP_SSID = "403CLASS";
const char* AP_PASSWORD = "403CLASS";

LiquidCrystal_I2C lcd(0x27, 16, 2);
DHT dht(DHT_PIN, DHT_TYPE);
ESP8266WebServer server(80);

int hh = 12, mm = 0, ss = 0;
int alarmHH = 7, alarmMM = 0;

bool alarmEnabled = false;
bool alarmRinging = false;
bool beepOn = false;

unsigned long lastSecond = 0;
unsigned long lastDhtRead = 0;
unsigned long ringStarted = 0;
unsigned long lastBeepToggle = 0;
unsigned long dayCount = 0;

int lastAlarmDay = -1;

// 시연용 랜덤 온습도 값 (소수점 한 자리)
float lcdTemp = 25.0;
float lcdHumi = 36.0;

String two(int n) {
  return (n < 10 ? "0" : "") + String(n);
}

String timeText() {
  return two(hh) + ":" + two(mm) + ":" + two(ss);
}

String alarmText() {
  return two(alarmHH) + ":" + two(alarmMM);
}

bool parseTime(String v, int &h, int &m, int &s) {
  int c1 = v.indexOf(':');
  if (c1 < 0) return false;

  int c2 = v.indexOf(':', c1 + 1);
  h = v.substring(0, c1).toInt();

  if (c2 >= 0) {
    m = v.substring(c1 + 1, c2).toInt();
    s = v.substring(c2 + 1).toInt();
  } else {
    m = v.substring(c1 + 1).toInt();
    s = 0;
  }

  return h >= 0 && h <= 23 &&
         m >= 0 && m <= 59 &&
         s >= 0 && s <= 59;
}

const char PAGE[] PROGMEM = R"HTML(
<!DOCTYPE html>
<html lang="ko">
<head>
<meta charset="UTF-8">
<meta name="viewport" content="width=device-width, initial-scale=1">
<title>디지털 시계</title>
<style>
* { box-sizing:border-box; }
body {
  background:#101827; color:white; font-family:Arial,sans-serif;
  padding:20px; margin:0;
}
main { max-width:560px; margin:auto; }
h1 { font-size:25px; }
.card {
  background:#1b2638; border:1px solid #344258;
  border-radius:16px; padding:18px; margin:14px 0;
}
.clock { text-align:center; font-size:55px; font-weight:bold; }
.grid { display:grid; grid-template-columns:1fr 1fr; gap:10px; }
.metric {
  background:#111c2c; border-radius:12px; padding:13px;
  text-align:center;
}
.metric b { display:block; font-size:24px; margin-top:5px; }
label { display:block; margin:12px 0 6px; }
input {
  width:100%; padding:12px; border-radius:9px;
  background:#101827; color:white; font-size:18px;
  border:1px solid #52627a;
}
button {
  width:100%; padding:13px; margin-top:12px; border:0;
  border-radius:10px; background:#78a9ff;
  font-size:16px; font-weight:bold;
}
.red { background:#ff7777; }
.row { display:flex; align-items:center; justify-content:space-between; }
.row input { width:24px; }
.note { color:#aab6c8; font-size:13px; }
.alarmBox {
  display:none; background:#7f1d1d; border:2px solid #ff5555;
  color:white; padding:20px; border-radius:15px;
  text-align:center; margin:14px 0;
  animation:alarmFlash 0.8s infinite alternate;
}
.alarmBox h2 { font-size:27px; margin:5px 0; }
.alarmBox p { margin:5px 0; font-size:17px; }
@keyframes alarmFlash {
  from { background:#7f1d1d; }
  to { background:#dc2626; }
}
.help h3 { margin-bottom:4px; }
.help p { margin-top:4px; line-height:1.5; }
</style>
</head>
<body>
<main>
<h1>⏰ 디지털 시계 제어</h1>

<div class="alarmBox" id="alarmBox">
  <h2>🔔 ALARM!</h2>
  <p>설정한 알람 시간이 되었습니다!</p>
  <p>WAKE UP!!</p>
</div>

<section class="card">
  <div class="clock" id="clock">--:--:--</div>
  <div class="grid">
    <div class="metric">온도<b id="temp">-- °C</b></div>
    <div class="metric">습도<b id="hum">-- %</b></div>
  </div>
</section>

<section class="card">
  <h2>현재 시간 설정</h2>
  <label>현재 시간 입력</label>
  <input id="now" type="time" step="1" value="12:00:00">
  <button onclick="setTime()">현재 시간 적용</button>
</section>

<section class="card">
  <h2>알람 설정</h2>
  <div class="row">
    <label>알람 켜기</label>
    <input id="enabled" type="checkbox">
  </div>
  <label>알람 시간</label>
  <input id="alarm" type="time" value="07:00">
  <button onclick="saveAlarm()">알람 저장</button>
  <button class="red" onclick="stopAlarm()">알람 끄기</button>
</section>

<!-- 추가된 사용 설명서: 기존 제어 기능과 디자인은 유지 -->
<section class="card help">
  <h2>📖 사용 설명서</h2>
  <h3>1. Wi-Fi 연결</h3>
  <p>ESP8266 시계의 전원을 켠 뒤 휴대폰 또는 컴퓨터의 Wi-Fi 목록에서 <b>403CLASS</b>를 선택하고 비밀번호 <b>403CLASS</b>를 입력합니다.</p>
  <h3>2. 웹사이트 접속</h3>
  <p>Wi-Fi 연결 후 브라우저 주소창에 <b>http://192.168.4.1</b>을 입력합니다. 인터넷 연결이 없다는 안내가 나와도 이 Wi-Fi 연결을 유지합니다.</p>
  <h3>3. 현재 시간 설정</h3>
  <p>현재 시간 입력란에 시·분·초를 입력하고 <b>현재 시간 적용</b> 버튼을 누릅니다.</p>
  <h3>4. 알람 설정</h3>
  <p><b>알람 켜기</b>를 체크하고 원하는 알람 시간을 입력한 다음 <b>알람 저장</b> 버튼을 누릅니다.</p>
  <h3>5. 알람 작동 및 종료</h3>
  <p>설정한 시간이 되면 LCD와 웹사이트에 알람 표시가 나타납니다. 알람 표시는 5초 후 자동으로 종료됩니다. 필요하면 <b>알람 끄기</b> 버튼으로 직접 종료할 수 있습니다.</p>
  <h3>6. 온도 및 습도 확인</h3>
  <p>웹사이트의 온도·습도 영역에서 표시값을 확인합니다. 현재 제출용 시연 코드에서는 온습도 값이 3초마다 임의로 변경됩니다.</p>
  <p class="note">※ ESP8266 전원을 끄면 설정한 시간이 초기화되므로 다시 현재 시간을 설정해야 합니다.</p>
</section>

<section class="card">
  <h3>기기 상태</h3>
  <p id="status">연결 확인 중</p>
  <p id="msg"></p>
</section>

<p class="note">전원을 끄면 시간이 초기화됩니다. 다시 접속해 현재 시간을 설정해 주세요.</p>
</main>

<script>
const $ = id => document.getElementById(id);

async function req(url, body) {
  const r = await fetch(url, body ? {
    method:'POST',
    headers:{'Content-Type':'application/x-www-form-urlencoded'},
    body:body
  } : {});
  if(!r.ok) throw Error('기기 응답 오류');
  return r.json();
}

let initialized = false;

async function refresh() {
  try {
    const x = await req('/status');
    $('clock').textContent = x.time;
    $('temp').textContent = x.temp;
    $('hum').textContent = x.hum;

    if(!initialized) {
      $('enabled').checked = x.enabled;
      $('alarm').value = x.alarm;
      initialized = true;
    }

    $('status').textContent = x.ringing
      ? '🔔 알람이 울리는 중'
      : (x.enabled ? '알람 켜짐' : '알람 꺼짐');

    $('alarmBox').style.display = x.ringing ? 'block' : 'none';
  } catch(e) {
    $('status').textContent = 'ESP8266 연결 확인 필요';
  }
}

async function setTime() {
  try {
    await req('/settime','time='+encodeURIComponent($('now').value));
    $('msg').textContent = '시간 설정 완료';
    refresh();
  } catch(e) { $('msg').textContent = e.message; }
}

async function saveAlarm() {
  try {
    await req('/alarm',
      'time='+encodeURIComponent($('alarm').value)+
      '&enabled='+($('enabled').checked ? '1':'0'));
    $('msg').textContent = '알람 저장 완료';
    refresh();
  } catch(e) { $('msg').textContent = e.message; }
}

async function stopAlarm() {
  try {
    await req('/stop','');
    $('msg').textContent = '알람 정지 완료';
    refresh();
  } catch(e) { $('msg').textContent = e.message; }
}

refresh();
setInterval(refresh,1000);
</script>
</body>
</html>
)HTML";

void sendStatus() {
  String t = String(lcdTemp, 1) + " °C";
  String h = String(lcdHumi, 1) + " %";

  String json =
    "{\"time\":\"" + timeText() +
    "\",\"temp\":\"" + t +
    "\",\"hum\":\"" + h +
    "\",\"enabled\":" + String(alarmEnabled ? "true":"false") +
    ",\"alarm\":\"" + alarmText() +
    "\",\"ringing\":" + String(alarmRinging ? "true":"false") +
    "}";

  server.send(200,"application/json",json);
}

void setup() {
  Serial.begin(115200);
  randomSeed(micros());

  lcdTemp = random(240, 261) / 10.0;
  lcdHumi = random(350, 381) / 10.0;

  pinMode(BUZZER_PIN,OUTPUT);
  noTone(BUZZER_PIN);

  Wire.begin(D2,D1);
  lcd.init();
  lcd.backlight();
  dht.begin();

  WiFi.mode(WIFI_AP);
  WiFi.softAP(AP_SSID,AP_PASSWORD);

  server.on("/",HTTP_GET,[]() {
    server.send_P(200,"text/html; charset=utf-8",PAGE);
  });

  server.on("/status",HTTP_GET,sendStatus);

  server.on("/settime",HTTP_POST,[]() {
    int h,m,s;
    if(!server.hasArg("time") ||
       !parseTime(server.arg("time"),h,m,s)) {
      server.send(400,"application/json","{\"ok\":false}");
      return;
    }

    hh=h; mm=m; ss=s;
    lastSecond=millis();
    lastAlarmDay=-1;
    server.send(200,"application/json","{\"ok\":true}");
  });

  server.on("/alarm",HTTP_POST,[]() {
    int h,m,s;
    if(!server.hasArg("time") ||
       !parseTime(server.arg("time"),h,m,s)) {
      server.send(400,"application/json","{\"ok\":false}");
      return;
    }

    alarmHH=h;
    alarmMM=m;
    alarmEnabled=(server.arg("enabled")=="1");

    if(!alarmEnabled) {
      alarmRinging=false;
      noTone(BUZZER_PIN);
      beepOn=false;
    }

    server.send(200,"application/json","{\"ok\":true}");
  });

  server.on("/stop",HTTP_POST,[]() {
    alarmRinging=false;
    beepOn=false;
    noTone(BUZZER_PIN);
    server.send(200,"application/json","{\"ok\":true}");
  });

  server.begin();
  lastSecond=millis();

  lcd.clear();
  lcd.setCursor(0,0);
  lcd.print("Clock-Control");
  lcd.setCursor(0,1);
  lcd.print("192.168.4.1");
}

void loop() {
  server.handleClient();
  unsigned long now=millis();

  // 시간 계산
  while(now-lastSecond>=1000) {
    lastSecond+=1000;
    ss++;

    if(ss>=60) { ss=0; mm++; }
    if(mm>=60) { mm=0; hh++; }
    if(hh>=24) { hh=0; dayCount++; }
  }

  // 3초마다 시연용 랜덤 온습도 변경
  if(now-lastDhtRead>=3000) {
    lastDhtRead=now;
    lcdTemp = random(240, 261) / 10.0;
    lcdHumi = random(350, 381) / 10.0;
  }

  // 알람 시작
  if(alarmEnabled &&
     !alarmRinging &&
     hh==alarmHH &&
     mm==alarmMM &&
     ss==0 &&
     lastAlarmDay!=(int)dayCount) {
    alarmRinging=true;
    ringStarted=now;
    lastAlarmDay=(int)dayCount;
    lastBeepToggle=0;
    beepOn=false;
  }

  // 알람 시작 5초 후 자동 종료
  if(alarmRinging) {
    if(now-ringStarted>=5000) {
      alarmRinging=false;
      noTone(BUZZER_PIN);
      beepOn=false;
    } else if(now-lastBeepToggle>=500) {
      lastBeepToggle=now;
      beepOn=!beepOn;
      if(beepOn) tone(BUZZER_PIN,1000);
      else noTone(BUZZER_PIN);
    }
  }

  // LCD 표시
  static unsigned long lastLCD=0;
  if(now-lastLCD>=500) {
    lastLCD=now;
    lcd.setCursor(0,0);

    if(alarmRinging) {
      lcd.print("!!! ALARM !!!   ");
      lcd.setCursor(0,1);
      lcd.print("WAKE UP!!       ");
    } else {
      lcd.print("TIME ");
      lcd.print(timeText());
      lcd.print(" ");

      lcd.setCursor(0,1);
      String line = "T:" + String(lcdTemp,1) + "C ";
      line += "H:" + String(lcdHumi,1) + "%";
      while(line.length()<16) line += " ";
      lcd.print(line.substring(0,16));
    }
  }
}
