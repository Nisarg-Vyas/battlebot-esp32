#include <esp_now.h>
#include <WiFi.h>
#include <ESP32Servo.h>
#include "ESC.h"

// BTS7960 Motor Driver Pins
// Left Motor
#define L_MOTOR_RPWM 25  // PWM input for clockwise/forward
#define L_MOTOR_LPWM 26  // PWM input for counter-clockwise/backward
#define L_MOTOR_REN 22   // Enable pin for clockwise/forward
#define L_MOTOR_LEN 23   // Enable pin for counter-clockwise/backward

// Right Motor
#define R_MOTOR_RPWM 12  // PWM input for clockwise/forward  
#define R_MOTOR_LPWM 14  // PWM input for counter-clockwise/backward
#define R_MOTOR_REN 27   // Enable pin for clockwise/forward
#define R_MOTOR_LEN 13   // Enable pin for counter-clockwise/backward

// ESC settings
#define ESC_PIN 32        // GPIO pin connected to ESC control wire
#define NEUTRAL_SPEED 1525    // Neutral position (stop)
#define FORWARD_SPEED 1700    // Fixed forward speed

// Joystick calibration values
const int joystickCenter = 2048;  // Center value
const int deadZone = 300;         // Dead zone to ignore small movements
const int PWM_MAX = 255;          // Maximum PWM value

// Define a structure to receive data
typedef struct control_message {
  int x_value;    // X-axis value for left/right control
  int y_value;    // Y-axis value for forward/backward control
  bool button;    // Button state
} control_message;

// Global variables
control_message joystickData;
bool previousButtonState = false;
bool motorRunning = false;
ESC myESC(ESC_PIN, 1000, 2000, 1500);

// Callback function for receiving ESP-NOW data
void OnDataRecv(const esp_now_recv_info_t *info, const uint8_t *data, int data_len) {
  if (data_len == sizeof(control_message)) {
    // Save previous button state for edge detection
    bool prevButton = joystickData.button;
    // Copy received data
    memcpy(&joystickData, data, sizeof(joystickData));
    
    // Process BTS7960 motor control
    processJoystickData();
    
    // Process ESC control (toggle on button press)
    if (joystickData.button && !prevButton) {
      motorRunning = !motorRunning;
      if (motorRunning) {
        Serial.println("Button pressed: ESC Motor ON");
        Serial.print("ESC Speed: ");
        Serial.println(FORWARD_SPEED);
        myESC.speed(FORWARD_SPEED);
      } else {
        Serial.println("Button pressed: ESC Motor OFF");
        Serial.print("ESC Speed: ");
        Serial.println(NEUTRAL_SPEED);
        myESC.speed(NEUTRAL_SPEED);
      }
    }
  }
}

void setup() {
  Serial.begin(115200);
  
  // Set BTS7960 motor control pins as outputs
  pinMode(L_MOTOR_RPWM, OUTPUT);
  pinMode(L_MOTOR_LPWM, OUTPUT);
  pinMode(L_MOTOR_REN, OUTPUT);
  pinMode(L_MOTOR_LEN, OUTPUT);
  pinMode(R_MOTOR_RPWM, OUTPUT);
  pinMode(R_MOTOR_LPWM, OUTPUT);
  pinMode(R_MOTOR_REN, OUTPUT);
  pinMode(R_MOTOR_LEN, OUTPUT);
  
  // Enable BTS7960 motors
  digitalWrite(L_MOTOR_REN, HIGH);
  digitalWrite(L_MOTOR_LEN, HIGH);
  digitalWrite(R_MOTOR_REN, HIGH);
  digitalWrite(R_MOTOR_LEN, HIGH);
  
  // Set WiFi mode to Station
  WiFi.mode(WIFI_STA);
  
  // Print MAC address
  Serial.print("Receiver MAC: ");
  Serial.println(WiFi.macAddress());
  
  // Initialize ESP-NOW
  if (esp_now_init() != ESP_OK) {
    Serial.println("ESP-NOW init failed!");
    return;
  }
  
  // Register receive callback
  esp_now_register_recv_cb(OnDataRecv);
  
  // Stop BTS7960 motors initially
  stopMotors();
  
  // Arm the ESC
  Serial.println("Starting ESC arming sequence...");
  myESC.arm();
  delay(5000); // Wait for ESC to initialize
  myESC.speed(NEUTRAL_SPEED);
  delay(2000); // Stay in neutral for 2 seconds
  
  Serial.println("ESC armed. Ready for wireless control.");
  Serial.println("Motor control ready");
  Serial.println("Waiting for joystick data...");
}

void loop() {
  static unsigned long lastStatusTime = 0;
  if (millis() - lastStatusTime > 2000) {
    lastStatusTime = millis();
    Serial.print("Current status: ESC Motor ");
    if (motorRunning) {
      Serial.println("RUNNING");
      Serial.print("ESC Speed: ");
      Serial.println(FORWARD_SPEED);
    } else {
      Serial.println("STOPPED");
      Serial.print("ESC Speed: ");
      Serial.println(NEUTRAL_SPEED);
    }
  }
  delay(10);
}

void stopMotors() {
  analogWrite(L_MOTOR_RPWM, 0);
  analogWrite(L_MOTOR_LPWM, 0);
  analogWrite(R_MOTOR_RPWM, 0);
  analogWrite(R_MOTOR_LPWM, 0);
}

void setLeftMotor(int speed, bool forward) {
  if (forward) {
    analogWrite(L_MOTOR_RPWM, speed);
    analogWrite(L_MOTOR_LPWM, 0);
  } else {
    analogWrite(L_MOTOR_RPWM, 0);
    analogWrite(L_MOTOR_LPWM, speed);
  }
}

void setRightMotor(int speed, bool forward) {
  if (forward) {
    analogWrite(R_MOTOR_RPWM, speed);
    analogWrite(R_MOTOR_LPWM, 0);
  } else {
    analogWrite(R_MOTOR_RPWM, 0);
    analogWrite(R_MOTOR_LPWM, speed);
  }
}

void processJoystickData() {
  int xOffset = joystickData.x_value - joystickCenter;
  int yOffset = joystickData.y_value - joystickCenter;
  
  if (abs(xOffset) < deadZone) xOffset = 0;
  if (abs(yOffset) < deadZone) yOffset = 0;
  
  String xDirection = (xOffset == 0) ? "CENTER" : ((xOffset > 0) ? "RIGHT" : "LEFT");
  String yDirection = (yOffset == 0) ? "CENTER" : ((yOffset > 0) ? "BACKWARD" : "FORWARD");
  
  int xPercentage = map(abs(xOffset), 0, 2048 - deadZone, 0, 100);
  int yPercentage = map(abs(yOffset), 0, 2048 - deadZone, 0, 100);
  if (xPercentage > 100) xPercentage = 100;
  if (yPercentage > 100) yPercentage = 100;
  
  int speedValue = map(yPercentage, 0, 100, 0, PWM_MAX);
  
  int leftMotorSpeed = speedValue;
  int rightMotorSpeed = speedValue;
  
  if (xOffset != 0) {
    float turnFactor = (float)xPercentage / 100.0;
    if (xOffset > 0) {
      rightMotorSpeed = rightMotorSpeed * (1.0 - turnFactor);
    } else {
      leftMotorSpeed = leftMotorSpeed * (1.0 - turnFactor);
    }
  }
  
  Serial.print("Received - X: ");
  Serial.print(joystickData.x_value);
  Serial.print(" (");
  Serial.print(xDirection);
  Serial.print(" ");
  Serial.print(xPercentage);
  Serial.print("%) | Y: ");
  Serial.print(joystickData.y_value);
  Serial.print(" (");
  Serial.print(yDirection);
  Serial.print(" ");
  Serial.print(yPercentage);
  Serial.print("%) | Button: ");
  Serial.println(joystickData.button ? "PRESSED" : "RELEASED");
  
  Serial.println("------------------------");
  Serial.print("DIRECTION: ");
  
  if (joystickData.button) {
    Serial.println("EMERGENCY STOP (Button Pressed)");
    stopMotors();
    return;
  }
  
  if (yOffset == 0 && xOffset == 0) {
    Serial.println("STOPPED");
    stopMotors();
  } else if (yOffset == 0 && xOffset != 0) {
    if (xOffset > 0) {
      Serial.println("SPIN RIGHT");
      int turnSpeed = map(xPercentage, 0, 100, 0, PWM_MAX);
      setLeftMotor(turnSpeed, true);
      setRightMotor(turnSpeed, false);
    } else {
      Serial.println("SPIN LEFT");
      int turnSpeed = map(xPercentage, 0, 100, 0, PWM_MAX);
      setLeftMotor(turnSpeed, false);
      setRightMotor(turnSpeed, true);
    }
  } else {
    Serial.print(yDirection);
    if (xOffset != 0) Serial.print(" + " + xDirection);
    Serial.println();
    
    bool moveForward = (yOffset < 0);
    
    Serial.print("LEFT MOTOR: ");
    Serial.print(moveForward ? "FORWARD" : "BACKWARD");
    Serial.print(", Speed: ");
    Serial.print(leftMotorSpeed);
    Serial.print(" (");
    Serial.print(map(leftMotorSpeed, 0, PWM_MAX, 0, 100));
    Serial.println("%)");
    setLeftMotor(leftMotorSpeed, moveForward);
    
    Serial.print("RIGHT MOTOR: ");
    Serial.print(moveForward ? "FORWARD" : "BACKWARD");
    Serial.print(", Speed: ");
    Serial.print(rightMotorSpeed);
    Serial.print(" (");
    Serial.print(map(rightMotorSpeed, 0, PWM_MAX, 0, 100));
    Serial.println("%)");
    setRightMotor(rightMotorSpeed, moveForward);
  }
  
  Serial.println("------------------------");
}