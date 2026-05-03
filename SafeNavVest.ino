/*
 * SafeNav Vest - ESP32 Controller
 * ================================
 * Receives BLE commands from the SafeNav phone app
 * and drives vibration motors + buzzer for haptic/audio feedback.
 *
 * Wiring:
 *   GPIO 25 → Left vibration motor (signal pin)
 *   GPIO 26 → Right vibration motor (signal pin)
 *   GPIO 27 → Passive buzzer (positive)
 *   Motors VCC → ESP32 3V3
 *   All GND → ESP32 GND
 *   Power Bank USB → ESP32 Micro USB
 */

#include <BLEDevice.h>
#include <BLEServer.h>
#include <BLEUtils.h>
#include <BLE2902.h>

// ============ Pin Definitions ============
#define MOTOR_LEFT   25
#define MOTOR_RIGHT  26
#define BUZZER       27

// ============ BLE UUIDs ============
// You can generate your own UUIDs at https://www.uuidgenerator.net/
#define SERVICE_UUID        "4fafc201-1fb5-459e-8fcc-c5c9c331914b"
#define CHARACTERISTIC_UUID "beb5483e-36e1-4688-b7f5-ea07361b26a8"

// ============ Buzzer Settings ============
#define BUZZER_FREQ_LOW   800   // Hz - gentle warning
#define BUZZER_FREQ_HIGH  2000  // Hz - urgent warning
#define BUZZER_CHANNEL    0     // ESP32 LEDC channel for tone

// ============ Global Variables ============
bool deviceConnected = false;
bool oldDeviceConnected = false;
String receivedCommand = "";
bool newCommand = false;

BLEServer* pServer = NULL;
BLECharacteristic* pCharacteristic = NULL;

// ============ BLE Callbacks ============

// Detect phone connect/disconnect
class MyServerCallbacks : public BLEServerCallbacks {
  void onConnect(BLEServer* pServer) {
    deviceConnected = true;
    Serial.println("Phone connected!");
    // Quick double buzz to confirm connection
    confirmBuzz();
  }

  void onDisconnect(BLEServer* pServer) {
    deviceConnected = false;
    Serial.println("Phone disconnected.");
  }
};

// Receive commands from the phone app
class MyCallbacks : public BLECharacteristicCallbacks {
  void onWrite(BLECharacteristic* pCharacteristic) {
    String value = pCharacteristic->getValue().c_str();
    if (value.length() > 0) {
      receivedCommand = value;
      newCommand = true;
      Serial.print("Received: ");
      Serial.println(receivedCommand);
    }
  }
};

// ============ Motor & Buzzer Functions ============

void vibrateLeft(int duration_ms) {
  digitalWrite(MOTOR_LEFT, HIGH);
  delay(duration_ms);
  digitalWrite(MOTOR_LEFT, LOW);
}

void vibrateRight(int duration_ms) {
  digitalWrite(MOTOR_RIGHT, HIGH);
  delay(duration_ms);
  digitalWrite(MOTOR_RIGHT, LOW);
}

void vibrateBoth(int duration_ms) {
  digitalWrite(MOTOR_LEFT, HIGH);
  digitalWrite(MOTOR_RIGHT, HIGH);
  delay(duration_ms);
  digitalWrite(MOTOR_LEFT, LOW);
  digitalWrite(MOTOR_RIGHT, LOW);
}

void buzzTone(int freq, int duration_ms) {
  ledcWriteTone(BUZZER_CHANNEL, freq);
  delay(duration_ms);
  ledcWriteTone(BUZZER_CHANNEL, 0); // silence
}

// Short double buzz to confirm BLE connection
void confirmBuzz() {
  vibrateLeft(100);
  delay(100);
  vibrateRight(100);
}

// Urgent alert: rapid buzzes + buzzer
void urgentAlert() {
  for (int i = 0; i < 3; i++) {
    vibrateBoth(150);
    buzzTone(BUZZER_FREQ_HIGH, 150);
    delay(100);
  }
}

// Gentle pulse pattern (e.g., rest stop nearby)
void gentlePulse() {
  for (int i = 0; i < 2; i++) {
    vibrateBoth(200);
    buzzTone(BUZZER_FREQ_LOW, 200);
    delay(300);
  }
}

// ============ Command Processing ============

void processCommand(String cmd) {
  cmd.trim();
  cmd.toUpperCase();

  if (cmd == "LEFT") {
    // Turn left - vibrate left shoulder
    vibrateLeft(500);
    Serial.println("-> Vibrate LEFT");
  }
  else if (cmd == "RIGHT") {
    // Turn right - vibrate right shoulder
    vibrateRight(500);
    Serial.println("-> Vibrate RIGHT");
  }
  else if (cmd == "STRAIGHT") {
    // Continue straight - quick both-side pulse
    vibrateBoth(200);
    Serial.println("-> Vibrate BOTH (go straight)");
  }
  else if (cmd == "OBSTACLE") {
    // Obstacle ahead - urgent alert
    urgentAlert();
    Serial.println("-> URGENT obstacle alert");
  }
  else if (cmd == "REST") {
    // Rest stop nearby - gentle notification
    gentlePulse();
    Serial.println("-> Gentle pulse (rest stop)");
  }
  else if (cmd == "TERRAIN") {
    // Uneven terrain warning - buzzer only
    buzzTone(BUZZER_FREQ_LOW, 300);
    delay(100);
    buzzTone(BUZZER_FREQ_LOW, 300);
    Serial.println("-> Terrain warning buzz");
  }
  else if (cmd == "STOP") {
    // Stop all outputs
    digitalWrite(MOTOR_LEFT, LOW);
    digitalWrite(MOTOR_RIGHT, LOW);
    ledcWriteTone(BUZZER_CHANNEL, 0);
    Serial.println("-> All outputs OFF");
  }
  else {
    Serial.print("Unknown command: ");
    Serial.println(cmd);
  }
}

// ============ Setup ============

void setup() {
  Serial.begin(115200);
  Serial.println("SafeNav Vest starting...");

  // Set pin modes
  pinMode(MOTOR_LEFT, OUTPUT);
  pinMode(MOTOR_RIGHT, OUTPUT);
  digitalWrite(MOTOR_LEFT, LOW);
  digitalWrite(MOTOR_RIGHT, LOW);

  // Setup buzzer using LEDC (ESP32's tone generator)
  ledcSetup(BUZZER_CHANNEL, 2000, 8); // channel, freq, resolution
  ledcAttachPin(BUZZER, BUZZER_CHANNEL);
  ledcWriteTone(BUZZER_CHANNEL, 0); // start silent

  // Initialize BLE
  BLEDevice::init("SafeNav-Vest");  // This name shows up on phone
  pServer = BLEDevice::createServer();
  pServer->setCallbacks(new MyServerCallbacks());

  // Create BLE Service
  BLEService* pService = pServer->createService(SERVICE_UUID);

  // Create BLE Characteristic (read + write)
  pCharacteristic = pService->createCharacteristic(
    CHARACTERISTIC_UUID,
    BLECharacteristic::PROPERTY_READ   |
    BLECharacteristic::PROPERTY_WRITE  |
    BLECharacteristic::PROPERTY_NOTIFY
  );
  pCharacteristic->setCallbacks(new MyCallbacks());
  pCharacteristic->addDescriptor(new BLE2902());

  // Start service and advertising
  pService->start();
  BLEAdvertising* pAdvertising = BLEDevice::getAdvertising();
  pAdvertising->addServiceUUID(SERVICE_UUID);
  pAdvertising->setScanResponse(true);
  pAdvertising->setMinPreferred(0x06);
  pAdvertising->setMinPreferred(0x12);
  BLEDevice::startAdvertising();

  Serial.println("BLE ready! Waiting for phone to connect...");
  Serial.println("Device name: SafeNav-Vest");
}

// ============ Main Loop ============

void loop() {
  // Process any new command from phone
  if (newCommand) {
    processCommand(receivedCommand);
    newCommand = false;
  }

  // Handle BLE reconnection
  if (!deviceConnected && oldDeviceConnected) {
    delay(500);
    pServer->startAdvertising();
    Serial.println("Restarting BLE advertising...");
    oldDeviceConnected = deviceConnected;
  }
  if (deviceConnected && !oldDeviceConnected) {
    oldDeviceConnected = deviceConnected;
  }

  delay(10); // Small delay to avoid busy loop
}
