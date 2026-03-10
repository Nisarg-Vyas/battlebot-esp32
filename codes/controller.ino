#include <esp_now.h>
#include <WiFi.h>

// Define joystick pins
#define JOYSTICK_X_PIN 34  // Analog pin for X-axis
#define JOYSTICK_Y_PIN 35  // Analog pin for Y-axis
#define JOYSTICK_SW_PIN 32 // Digital pin for joystick button

// MAC Address of the receiver (REPLACE WITH YOUR RECEIVER'S MAC ADDRESS)
uint8_t receiverMac[] = {0xF4, 0x65, 0x0B, 0x54, 0xB2, 0xD4};

// Define a structure to send data
typedef struct control_message {
  int x_value;    // X-axis value for left/right control
  int y_value;    // Y-axis value for forward/backward control
  bool button;    // Button state for ESC control
} control_message;

// Create a structured object
control_message joystickData;

// Joystick calibration values
const int joystickCenter = 2048;  // Center value (may need calibration)
const int deadZone = 300;         // Dead zone to ignore small movements

// Button debounce settings
unsigned long lastDebounceTime = 0;
unsigned long debounceDelay = 50;    // Debounce time in milliseconds
int lastButtonState = HIGH;          // Assuming pull-up resistor
int buttonState = HIGH;
bool buttonPressed = false;

// Status LED
#define STATUS_LED 2  // Built-in LED on most ESP32 boards

// Send callback
void OnDataSent(const uint8_t *mac_addr, esp_now_send_status_t status) {
  // Visual indication of send status
  if (status == ESP_NOW_SEND_SUCCESS) {
    digitalWrite(STATUS_LED, HIGH);  // Flash LED briefly for successful send
    delay(5);
    digitalWrite(STATUS_LED, LOW);
  }
  
  // Print status every 20 packets (to reduce serial output)
  static int packetCount = 0;
  if (++packetCount % 20 == 0) {
    Serial.print("Packet #");
    Serial.print(packetCount);
    Serial.print(" Send Status: ");
    Serial.println(status == ESP_NOW_SEND_SUCCESS ? "Success" : "Fail");
  }
}

void setup() {
  Serial.begin(115200);
  
  // Set joystick pins
  pinMode(JOYSTICK_X_PIN, INPUT);
  pinMode(JOYSTICK_Y_PIN, INPUT);
  pinMode(JOYSTICK_SW_PIN, INPUT_PULLUP); // Button uses pull-up resistor
  
  // Set status LED
  pinMode(STATUS_LED, OUTPUT);
  digitalWrite(STATUS_LED, LOW);
  
  // Set WiFi mode
  WiFi.mode(WIFI_STA);
  
  // Print this ESP32's MAC address for reference
  Serial.print("Sender MAC: ");
  Serial.println(WiFi.macAddress());
  
  // Initialize ESP-NOW
  if (esp_now_init() != ESP_OK) {
    Serial.println("ESP-NOW init failed!");
    return;
  }
  
  // Register send callback
  esp_now_register_send_cb(OnDataSent);
  
  // Add peer (receiver)
  esp_now_peer_info_t peerInfo = {};
  memcpy(peerInfo.peer_addr, receiverMac, 6);
  peerInfo.channel = 0; // Auto channel selection
  peerInfo.encrypt = false;
  
  if (esp_now_add_peer(&peerInfo) != ESP_OK) {
    Serial.println("Failed to add peer!");
    return;
  }
  
  // Indicate setup completion
  for (int i = 0; i < 5; i++) {
    digitalWrite(STATUS_LED, HIGH);
    delay(100);
    digitalWrite(STATUS_LED, LOW);
    delay(100);
  }
  
  Serial.println("Joystick control initialized");
  Serial.println("Moving joystick to control motors, press button to toggle ESC");
}

void processButton() {
  // Read the current state of the button
  int reading = digitalRead(JOYSTICK_SW_PIN);
  
  // Check if button changed, due to noise or pressing
  if (reading != lastButtonState) {
    // Reset the debouncing timer
    lastDebounceTime = millis();
  }
  
  // If sufficient time has passed since last change
  if ((millis() - lastDebounceTime) > debounceDelay) {
    // If the button state has changed
    if (reading != buttonState) {
      buttonState = reading;
      
      // LOW means the button is pressed (assuming pull-up resistor)
      if (buttonState == LOW) {
        buttonPressed = true;
        Serial.println("Button pressed - ESC toggle command sent");
      }
    }
  }
  
  // Update the button value in joystickData
  joystickData.button = (buttonState == LOW);
  
  // Save last button state
  lastButtonState = reading;
}

void loop() {
  // Read joystick X/Y values
  joystickData.x_value = analogRead(JOYSTICK_X_PIN);
  joystickData.y_value = analogRead(JOYSTICK_Y_PIN);
  
  // Process button with debounce
  processButton();
  
  // Calculate joystick offsets from center
  int xOffset = joystickData.x_value - joystickCenter;
  int yOffset = joystickData.y_value - joystickCenter;
  
  // Apply dead zone
  if (abs(xOffset) < deadZone) xOffset = 0;
  if (abs(yOffset) < deadZone) yOffset = 0;
  
  // Calculate speed percentage (0-100%)
  int xSpeed = map(abs(xOffset), 0, 2048 - deadZone, 0, 100);
  int ySpeed = map(abs(yOffset), 0, 2048 - deadZone, 0, 100);
  
  // Get direction
  String xDirection = (xOffset == 0) ? "CENTER" : ((xOffset > 0) ? "RIGHT" : "LEFT");
  String yDirection = (yOffset == 0) ? "CENTER" : ((yOffset > 0) ? "BACKWARD" : "FORWARD");
  
  // Display info on sender's serial monitor (only update if significant change or button press)
  static int lastXSpeed = 0;
  static int lastYSpeed = 0;
  static String lastXDir = "CENTER";
  static String lastYDir = "CENTER";
  
  // Update display if there's significant change or button was just pressed
  if (abs(xSpeed - lastXSpeed) > 5 || abs(ySpeed - lastYSpeed) > 5 || 
      lastXDir != xDirection || lastYDir != yDirection || buttonPressed) {
    
    Serial.print("X: ");
    Serial.print(joystickData.x_value);
    Serial.print(" (");
    Serial.print(xDirection);
    Serial.print(" ");
    Serial.print(xSpeed);
    Serial.print("%) | Y: ");
    Serial.print(joystickData.y_value);
    Serial.print(" (");
    Serial.print(yDirection);
    Serial.print(" ");
    Serial.print(ySpeed);
    Serial.print("%) | Button: ");
    Serial.println(joystickData.button ? "PRESSED" : "RELEASED");
    
    // Update last values
    lastXSpeed = xSpeed;
    lastYSpeed = ySpeed;
    lastXDir = xDirection;
    lastYDir = yDirection;
    buttonPressed = false;
  }
  
  // Send the message via ESP-NOW
  esp_err_t result = esp_now_send(receiverMac, (uint8_t *)&joystickData, sizeof(joystickData));
  
  if (result != ESP_OK) {
    Serial.println("Error sending joystick data");
  }
  
  // Short delay to prevent flooding
  delay(50);  // Reduced delay for more responsive control
}