#include <Arduino.h>    // Core Arduino functions
#include <Keypad.h>     // Keypad input library
#include <ESP32Servo.h> // Library for controlling servos with ESP32
#include <WiFi.h>
#include <HTTPClient.h>


Servo lockServo; // Declare a Servo object to control the locking mechanism


const char *ssid = "CompEng-2.4G";
const char *password = "";
const String site = "http://192.168.2.103:5000/data";


// Setup for the 4x3 keypad
const byte ROWS = 4;
const byte COLS = 3;
char keys[ROWS][COLS] = { // Characters for each key
    {'1', '2', '3'},
    {'4', '5', '6'},
    {'7', '8', '9'},
    {'*', '0', '#'}};


// Wiring setup: digital pins connected to keypad rows and columns
byte rowPins[ROWS] = {26, 25, 17, 16};
byte colPins[COLS] = {27, 14, 12};


// Create keypad object using keymap and pin configuration
Keypad keypad = Keypad(makeKeymap(keys), rowPins, colPins, ROWS, COLS);


// System password
const String safePassword = "5409";
String input = ""; // User input buffer


// Hardware pin assignments
const int redLED = 23;
const int greenLED = 19;
const int buzz = 18;
const int servo = 13;
const int temp = 39;


// Temperature threshold for lockout (absurdly high here — may need adjusting)
const float tempThreshold = 100000000000.0;


// Unlock state tracking
bool isUnlocked = false;
unsigned long unlockStartTime = 0;
const unsigned long unlockDuration = 5000; // Auto-lock after 5 seconds


// Buzzer timing and control
bool isBuzzing = false;
int buzzCount = 0;
unsigned long lastBuzzTime = 0;
const unsigned long buzzInterval = 200; // Time between buzz toggles


// Temperature-based lockout tracking
unsigned long tempLockoutStart = 0;
const unsigned long tempLockoutDuration = 1000; // 1 second lockout response


HTTPClient http;
// Function declarations
void updateBuzzer();
void startBuzz(int times);
void lockSafe();
void unlockSafe();
float readTemperature();


void setup()
{
  Serial.begin(9600);
  WiFi.begin(ssid, password);
  Serial.println("Connecting to WiFi");
  while (WiFi.status() != WL_CONNECTED)
  {
    delay(500);
    Serial.println("...");
  }
  Serial.println("Connected!");
  if (WiFi.status() == WL_CONNECTED)
  {
    http.begin(site);
    http.addHeader("Content-Type", "application/json");
    String payload = "{\"currentPasswordTyped\": \"\", \"lastKeyTyped\": \"\", \"unlocked\": false}";
    int httpCode = http.POST(payload);


    if (httpCode > 0)
    {
      Serial.printf("POST... code: %d\n", httpCode);
      String response = http.getString();
      Serial.println("Response: ");
      Serial.println(response);
    }
    else
    {
      Serial.printf("POST failed, error: s%\n", http.errorToString(httpCode).c_str());
    }


    http.end();
  }


  // Set output devices to OUTPUT mode
  pinMode(redLED, OUTPUT);
  pinMode(greenLED, OUTPUT);
  pinMode(buzz, OUTPUT);


  // Attach the servo to its pin and set initial locked position
  lockServo.attach(servo);
  lockServo.write(90); // Locked position


  // Initial LED and buzzer states
  digitalWrite(redLED, HIGH);
  digitalWrite(greenLED, LOW);
  digitalWrite(buzz, LOW);


  // Start serial communication for debugging
  Serial.println("Safe locked.");
}


void loop()
{
  // Read temperature
  float temperature = readTemperature();


  // If temperature exceeds threshold, go into lockdown
  if (temperature >= tempThreshold)
  {
    digitalWrite(redLED, HIGH);
    digitalWrite(greenLED, LOW);
    lockServo.write(90); // Lock the safe


    // Start lockdown warning if first triggered
    if (tempLockoutStart == 0)
    {
      Serial.println("Temperature too high! Lockdown active.");
      startBuzz(3);                // Triple buzz
      tempLockoutStart = millis(); // Start cooldown timer
    }


    // Maintain lockdown for tempLockoutDuration
    if (millis() - tempLockoutStart < tempLockoutDuration)
    {
      updateBuzzer();
      return; // Skip rest of loop while in temp lockdown
    }
    else
    {
      tempLockoutStart = 0; // Reset lockout state
    }
  }


  updateBuzzer(); // Update buzzer if buzzing is active


  // Auto-lock if unlock duration exceeded
  // if (isUnlocked && millis() - unlockStartTime >= unlockDuration)
  // {
  //   lockSafe();
  // }


  // Read keypad input
  char key = keypad.getKey();
  if (key)
  {
    if (key == '#')
    { // '#' means enter/submit password
      if (input == safePassword)
      {
        http.begin(site);
        http.addHeader("Content-Type", "application/json");
        String payload = "{\"unlocked\": true}";
        int httpCode = http.POST(payload);
        http.end();
        unlockSafe();
      }
      else
      {
        Serial.println("Password incorrect.");
        http.begin(site);
        http.addHeader("Content-Type", "application/json");
        String payload = "{\"unlocked\": false}";
        int httpCode = http.POST(payload);
        http.end();
        lockSafe();
        startBuzz(3); // Triple buzz for wrong code
      }
      input = ""; // Clear input
    }
    else if (key == '*')
    {
      input = ""; // '*' clears the input buffer
      http.begin(site);
      http.addHeader("Content-Type", "application/json");
      String payload = "{\"currentPasswordTyped\": \"" + input + "\", \"lastKeyTyped\": \"" + key + "\"}";
      int httpCode = http.POST(payload);
      http.end();
    }
    else
    {
      input += key; // Add digit to input
      http.begin(site);
      http.addHeader("Content-Type", "application/json");
      String payload = "{\"currentPasswordTyped\": \"" + input + "\", \"lastKeyTyped\": \"" + key + "\"}";
      int httpCode = http.POST(payload);
      http.end();
    }
  }
}


// Convert analog sensor reading into temperature (if using TMP36-style sensor)
float readTemperature()
{
  int reading = analogRead(temp);
  float voltage = reading * 5.0 / 1023.0; // Convert to voltage (assumes 5V ref)
  return (voltage - 0.5) * 100.0;         // Convert voltage to Celsius
}


// Unlocks the safe
void unlockSafe()
{
  Serial.println("Password correct, safe unlocked!");
  digitalWrite(redLED, LOW);
  digitalWrite(greenLED, HIGH);
  lockServo.write(0); // Unlock position
  startBuzz(1);       // Single buzz
  isUnlocked = true;
  unlockStartTime = millis(); // Start auto-lock timer
}


// Locks the safe
void lockSafe()
{
  Serial.println("Safe locked.");
  startBuzz(1);
  lockServo.write(90);
  digitalWrite(greenLED, LOW);
  digitalWrite(redLED, HIGH);
  isUnlocked = false;
}


// Starts a buzz sequence (buzzes `times` times)
void startBuzz(int times)
{
  isBuzzing = true;
  buzzCount = times * 2; // Each buzz has ON + OFF (2 steps)
  lastBuzzTime = millis();
  digitalWrite(buzz, HIGH);
}


// Handles timing for buzzing
void updateBuzzer()
{
  if (isBuzzing && millis() - lastBuzzTime >= buzzInterval)
  {
    digitalWrite(buzz, !digitalRead(buzz)); // Toggle buzzer
    lastBuzzTime = millis();
    buzzCount--;
    if (buzzCount == 0)
    {
      isBuzzing = false;
      digitalWrite(buzz, LOW); // Ensure buzzer is off at end
    }
  }
}
