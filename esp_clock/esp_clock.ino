#include <ESP8266WiFi.h>
#include <ESP8266WiFiMulti.h>
#include <ESP8266HTTPClient.h>
#include <ArduinoJson.h>
#include <MD_Parola.h>
#include <MD_MAX72XX.h>
#include <SPI.h>
#include <time.h>
#include <WiFiClientSecure.h> 
// Define hardware type and number of cascaded LED matrices
#define HARDWARE_TYPE MD_MAX72XX::FC16_HW
#define MAX_DEVICES 4
#define CS_PIN 15  // For NodeMCU, CS is usually connected to GPIO15.

// Define the push button pin
#define BUTTON_PIN 5

ESP8266WiFiMulti wifiMulti;
MD_Parola display = MD_Parola(HARDWARE_TYPE, CS_PIN, MAX_DEVICES);

// Function names array
const char* functionNames[] = {"Weather", "Time"};
const int numFunctions = sizeof(functionNames) / sizeof(functionNames[0]);
int currentFunctionIndex = 0;  // Start with first function

// WiFi credentials
const char* ssid = "Mugla";
const char* password = "mentese123";

time_t baseTime;          // Time from NTP sync
unsigned long baseMillis; // Value of millis() at NTP sync
time_t currentInternalTime = 0; // Holds the computed current time
// Set the synchronization interval (for example, 1 hour)
const unsigned long syncInterval = 3600000; // 1 hour in milliseconds
unsigned long lastSyncTime = 0;


// OpenWeatherMap API key and city
String weatherApiKey = "27bc2fb4c5f90ffb5a28c9672588ac22";
String GOOGLE_API_KEY = "AIzaSyDY-YJp0x2tZs6JLZ4WcGD5mwsKdPppgKk";

String city = "";
// Update intervals
const unsigned long debounceDelay = 200;  // Button debounce delay
unsigned long lastDebounceTime = 0;
bool lastButtonState = HIGH;
bool buttonPressed = false;

unsigned long lastWeatherUpdate = 0;
const unsigned long weatherUpdateInterval = 60000;  // Update weather every 60 sec

unsigned long lastTimeUpdate = 0;
const unsigned long timeUpdateInterval = 500;  // Update time every 0.5 sec

// Global variable to store the current display message
String currentMessage = "";

// Screen brightness management
const unsigned long dimDelay = 5000;   // 5 seconds to dim the screen
const unsigned long brightDuration = 10000; // 10 seconds of bright screen after a button press
unsigned long lastActivityTime = 0;    // Track last button press or screen update
bool isBright = true;                  // Track screen brightness state

// Global variable for non-blocking WiFi reconnection
unsigned long lastReconnectAttempt = 0;
const unsigned long reconnectInterval = 5000; // try every 5 seconds
unsigned long lastPingTime = 0;
const unsigned long pingInterval = 60000;  // 60 seconds
bool wifiConnectedPrinted = false;  // Global flag
// Define clap detection parameters
unsigned long lastClapTime = 0;
const unsigned long clapDebounceInterval = 500; // 500 ms debounce interval
const int clapThreshold = 1000; // Adjust based on your mic sensitivity




#include <KickFFT.h>  // Ensure you have installed KickFFT by Linnes Lab

// FFT configuration
#define SAMPLES 128             // Must be a power of 2 (supported sizes: 32, 64, 128, 256, etc.)
#define SAMPLING_FREQUENCY 4000 // Hz, adjust as needed

unsigned int sampling_period_us;
unsigned long microseconds;

// Microphone pin and FFT buffers
const int MIC_PIN = A0;         // Analog pin connected to your microphone
int16_t fftInput[SAMPLES];      // Use int16_t as expected by KickFFT
uint32_t fftOutput[SAMPLES];    // Output array for FFT magnitudes

// Quick amplitude check threshold (for the “clap-like” gating)
const int16_t QUICK_AMPLITUDE_THRESHOLD = 100;  // Adjust as needed

// Whistle detection thresholds (set these based on your testing)
const float WHISTLE_MIN_FREQ = 1000.0;   // Minimum frequency (Hz) for a whistle
const float WHISTLE_MAX_FREQ = 3000.0;   // Maximum frequency (Hz) for a whistle
const float AMPLITUDE_THRESHOLD = 5500.0; // FFT amplitude threshold

// Variables for non-blocking scheduling
unsigned long lastFFTTime = 0;
const unsigned long fftInterval = 50;  // Check every 50 ms (adjust as needed)

bool isLoudSound() {
  // Take one analog sample and subtract the DC offset (assumed to be 512)
  int16_t sample = (int16_t)analogRead(MIC_PIN) - 512;
  // Check if the absolute value exceeds our threshold
  return (abs(sample) > QUICK_AMPLITUDE_THRESHOLD);
}




// Custom function to extract the city name from the reverse geocode JSON payload
String extractCity(String payload) {
  int pos = 0;
  while ((pos = payload.indexOf("\"locality\"", pos)) != -1) {
    // Find the "long_name" that comes before this "locality" marker.
    int longNamePos = payload.lastIndexOf("\"long_name\"", pos);
    if (longNamePos == -1) break;
    
    int colonPos = payload.indexOf(":", longNamePos);
    if (colonPos == -1) break;
    
    int startQuote = payload.indexOf("\"", colonPos);
    if (startQuote == -1) break;
    
    int endQuote = payload.indexOf("\"", startQuote + 1);
    if (endQuote == -1) break;
    
    String candidate = payload.substring(startQuote + 1, endQuote);
    
    // Now, search for the types block starting after the candidate.
    int typesStart = payload.indexOf("[", endQuote);
    if (typesStart == -1) break;
    int typesEnd = payload.indexOf("]", typesStart);
    if (typesEnd == -1) break;
    String typesBlock = payload.substring(typesStart, typesEnd + 1);
    
    // Check if the types block includes "locality" and does NOT include unwanted types.
    if (typesBlock.indexOf("\"locality\"") != -1 &&
        typesBlock.indexOf("\"administrative_area_level_3\"") == -1) {
      return candidate;
    }
    
    pos = endQuote + 1;
  }
  return "";
}


String urlencode(String str) {
  String encoded = "";
  char c;
  char code0;
  char code1;
  for (int i = 0; i < str.length(); i++) {
    c = str.charAt(i);
    if (isalnum(c)) {
      encoded += c;
    } else {
      encoded += '%';
      code0 = (c >> 4) & 0xF;
      code1 = c & 0xF;
      encoded += (code0 > 9) ? char(code0 - 10 + 'A') : char(code0 + '0');
      encoded += (code1 > 9) ? char(code1 - 10 + 'A') : char(code1 + '0');
    }
  }
  return encoded;
}



void setup() {
    Serial.begin(115200);
    delay(10);
    Serial.println();

     // Calculate the sampling period in microseconds (1 / sampling frequency)
    sampling_period_us = round(1000000 * (1.0 / SAMPLING_FREQUENCY));
    yield();

    pinMode(BUTTON_PIN, INPUT_PULLUP);

    display.begin();
    display.setIntensity(5);
    display.displayClear();

    WiFi.mode(WIFI_STA);
    WiFi.setSleepMode(WIFI_NONE_SLEEP);
    
    // Connect to WiFi
    wifiMulti.addAP(ssid, password);
    Serial.println("Connecting to WiFi...");
    while (wifiMulti.run() != WL_CONNECTED) {
        display.displayText("CONNECTING", PA_CENTER, 100, 1000, PA_SCROLL_LEFT, PA_SCROLL_LEFT);
        display.displayAnimate();
        delay(100);
    }
    Serial.println("\nConnected to WiFi!");
    Serial.println(WiFi.localIP());

    // Configure NTP
    configTime(3600, 0, "pool.ntp.org", "time.nist.gov");

    // Wait for NTP time synchronization
    Serial.print("Waiting for NTP sync...");
    time_t now = time(nullptr);
    while (now < 100000) {
        delay(500);
        now = time(nullptr);
    }
    Serial.println("NTP time synchronized!");
    baseTime = now;
    baseMillis = millis();
    lastSyncTime = millis();

    // Fetch initial weather data
    fetchLocation(); 
    fetchWeather();
    lastWeatherUpdate = millis();
    lastTimeUpdate = millis();
}

void loop() {
  // 1. Check WiFi connectivity and attempt reconnection if needed,
  //    but don’t exit the loop entirely.
  bool wifiConnected = (WiFi.status() == WL_CONNECTED);
  if (!wifiConnected) {
    if (millis() - lastReconnectAttempt > reconnectInterval) {
      Serial.println("WiFi lost, attempting reconnection...");
      wifiMulti.run();
      lastReconnectAttempt = millis();
    }
  }

  // 2. If WiFi is connected, perform tasks that require it.
  if (wifiConnected) {
    // WiFi Ping (for connection keep-alive or debugging)
    if (millis() - lastPingTime > pingInterval) {
      pingServer();
      lastPingTime = millis();
    }
    
    // Weather update: Only in Weather mode and if it's time
    if (currentFunctionIndex == 0 && millis() - lastWeatherUpdate > weatherUpdateInterval) {
      fetchWeather();
      lastWeatherUpdate = millis();
    }
  }

  // 3. Process other tasks that don't require WiFi:
  detectClap();

  // Adjust display brightness based on activity
  if (isBright && millis() - lastActivityTime > brightDuration) {
    display.setIntensity(1);  // Dim the display
    isBright = false;
  }
  if (buttonPressed) {
    display.setIntensity(5);  // Brighten the display
    isBright = true;
    lastActivityTime = millis();
  }

  // Detect button press for mode toggling
  bool currentButtonState = digitalRead(BUTTON_PIN);
  if (currentButtonState == LOW && lastButtonState == HIGH && (millis() - lastDebounceTime) > debounceDelay) {
    lastDebounceTime = millis();
    buttonPressed = true;
  }
  if (buttonPressed && currentButtonState == HIGH && lastButtonState == LOW) {
    buttonPressed = false;
    currentFunctionIndex = (currentFunctionIndex + 1) % numFunctions;
    Serial.print("Current Function: ");
    Serial.println(functionNames[currentFunctionIndex]);
    display.displayClear();
    if (currentFunctionIndex == 0) {
      fetchWeather();
    } else {
      showTime();
    }
    display.displayReset();
  }
  lastButtonState = currentButtonState;

  // Ensure weather text scrolls continuously if in weather mode
  if (currentFunctionIndex == 0 && display.displayAnimate()) {
    display.displayReset();
  }

  // 4. Whistle detection: This is independent of WiFi connectivity.
  //    We use our non-blocking scheduling to run the detection periodically.
  if (millis() - lastFFTTime >= fftInterval) {
    lastFFTTime = millis();
    detectWhistle();
  }

  // 5. Time Synchronization (only if WiFi is connected)
  if (wifiConnected) {
    unsigned long currentMillis = millis();
    if (currentMillis - lastSyncTime > syncInterval) {
      time_t now = time(nullptr);
      if (now > 1600000000) {  // Ensure realistic time value
        baseTime = now;
        baseMillis = currentMillis;
        lastSyncTime = currentMillis;
        Serial.println("Resynchronized with NTP!");
      }
    }
  }

  // 6. If in Time mode, update the internal time display
  if (currentFunctionIndex == 1) {
    updateInternalTime();
  }

  // 7. Animate the display (this should be as non-blocking as possible)
  display.displayAnimate();
}





void pingServer() {
    if (WiFi.status() == WL_CONNECTED) {
        WiFiClient client;
        if (client.connect("google.com", 80)) {
            client.stop();
            Serial.println("Ping successful");
        } else {
            Serial.println("Ping failed, reconnecting...");
            wifiMulti.run();
        }
    }
}





void detectClap() {
  int soundLevel = analogRead(A0);
  // Optional: print the sound level for debugging
  // Serial.print("Sound level: "); Serial.println(soundLevel);
  if (soundLevel > clapThreshold && (millis() - lastClapTime > clapDebounceInterval)) {
    lastClapTime = millis();
    Serial.print("Clap detected (sound level: ");
    Serial.print(soundLevel);
    Serial.println(")! Sending play/pause command...");
    if (WiFi.status() == WL_CONNECTED) {
      playPauseMusic();
    } else {
      Serial.println("WiFi not connected");
    }
    yield();  // Allow background tasks to run
  }
}

void playPauseMusic() {
  if (WiFi.status() == WL_CONNECTED) {
    HTTPClient http;
    WiFiClient client;  // Plain HTTP client is fine for local network
    String url = "http://192.168.178.22:5000/playpause";  
    Serial.print("Sending play/pause request to: ");
    Serial.println(url);
    
    http.begin(client, url);
    int httpCode = http.GET();
    if (httpCode > 0) {
      String response = http.getString();
      Serial.print("Play/Pause command sent. Response: ");
      Serial.println(response);
    } else {
      Serial.print("Error sending play/pause command: ");
      Serial.println(http.errorToString(httpCode));
    }
    http.end();
  } else {
    Serial.println("WiFi not connected in playPauseMusic()");
  }
  yield();  // Yield after finishing HTTP call
}



void performFFT() {
  // Collect SAMPLES samples from the microphone
  for (int i = 0; i < SAMPLES; i++) {
    microseconds = micros(); // Get current timestamp
    // Read the sample and subtract DC offset (assumed 512)
    fftInput[i] = (int16_t)analogRead(MIC_PIN) - 512;
    // Wait until it's time for the next sample
    while (micros() < (microseconds + sampling_period_us)) {
      // Busy-wait; do not call yield() here so that timing remains consistent
    }
  }

  // Perform FFT using KickFFT; this populates fftOutput with magnitude values
  KickFFT<int16_t>::fft(SAMPLES, fftInput, fftOutput);

  // Find the index of the highest magnitude (peak) in the FFT output
  int peakIndex = 0;
  uint32_t peakMagnitude = 0;
  for (int i = 0; i < SAMPLES; i++) {
    if (fftOutput[i] > peakMagnitude) {
      peakMagnitude = fftOutput[i];
      peakIndex = i;
    }
  }
  
  // Calculate the frequency corresponding to the peak index
  float peakFrequency = (peakIndex * SAMPLING_FREQUENCY) / (float)SAMPLES;

  // Print debugging information
  Serial.print("Peak Frequency: ");
  Serial.print(peakFrequency);
  Serial.print(" Hz, Amplitude: ");
  Serial.println(peakMagnitude);

  // Check if the FFT analysis meets our whistle criteria
  if (peakFrequency >= WHISTLE_MIN_FREQ &&
      peakFrequency <= WHISTLE_MAX_FREQ &&
      peakMagnitude > AMPLITUDE_THRESHOLD) {
    Serial.println("Whistle detected!");
    // Here you can call your function to change the song, e.g., changeSong();
      // Trigger next song
  nextSong();
  }
}
void detectWhistle() {
  // First, perform a quick amplitude check
  if (!isLoudSound()) {
    // Sound is not loud enough; skip FFT processing
    return;
  }
  // Otherwise, perform the full FFT analysis
  performFFT();
}
void nextSong() {
  if (WiFi.status() == WL_CONNECTED) {
    HTTPClient http;
    WiFiClient client;  // Plain HTTP client is sufficient for local network requests
    // Change the URL to your server's endpoint that triggers "next song"
    String url = "http://192.168.178.22:5000/next";
    Serial.print("Sending next song request to: ");
    Serial.println(url);
    
    http.begin(client, url);
    int httpCode = http.GET();
    
    if (httpCode > 0) {
      String response = http.getString();
      Serial.print("Next song command sent. Response: ");
      Serial.println(response);
    } else {
      Serial.print("Error sending next song command: ");
      Serial.println(http.errorToString(httpCode));
    }
    
    http.end();
  } else {
    Serial.println("WiFi not connected, cannot send next song command.");
  }
}







// Example: fetch approximate lat/lng from Geolocation API
void getApproxCoordinatesFromGoogle(float &latitude, float &longitude) {
  HTTPClient http;
  // Use a secure client instead of WiFiClient
  WiFiClientSecure client;
  client.setInsecure(); // Disable certificate validation for testing

  String geoUrl = "https://www.googleapis.com/geolocation/v1/geolocate?key=" + GOOGLE_API_KEY;
  Serial.println("Geolocation URL: " + geoUrl);

  http.begin(client, geoUrl);
  Serial.println("Sending geolocation POST request...");
  int httpCode = http.POST("{}"); // Send an empty JSON POST
  Serial.println("HTTP POST code: " + String(httpCode));

  if (httpCode > 0) {
    String geoPayload = http.getString();
    Serial.println("Geolocation payload:");
    Serial.println(geoPayload);

    StaticJsonDocument<512> doc;
    DeserializationError error = deserializeJson(doc, geoPayload);
    if (!error) {
      Serial.println("JSON parsed successfully from geolocation payload.");
      // Extract lat/lng from "location" object
      JsonObject loc = doc["location"];
      if (!loc.isNull()) {
        latitude = loc["lat"].as<float>();
        longitude = loc["lng"].as<float>();
        Serial.printf("Extracted Coordinates: Lat = %f, Lng = %f\n", latitude, longitude);
      } else {
        Serial.println("Error: 'location' object not found in geolocation payload.");
      }
    } else {
      Serial.print("JSON parse error: ");
      Serial.println(error.c_str());
    }
  } else {
    Serial.println("Geolocation HTTP error: " + String(httpCode));
  }
  http.end();
}



void fetchLocation() {
  Serial.println("Starting fetchLocation()...");
  // Step 1: Get current location (latitude and longitude)
  float latitude = 0.0, longitude = 0.0;
  Serial.println("Calling getApproxCoordinatesFromGoogle()...");
  getApproxCoordinatesFromGoogle(latitude, longitude);  // Fill these from the Geolocation API
  Serial.printf("Coordinates received: Lat = %f, Lng = %f\n", latitude, longitude);

  // Check if we got valid coordinates
  if (latitude == 0.0 && longitude == 0.0) {
    Serial.println("Warning: Coordinates are 0.0,0.0. Geolocation may have failed.");
    return;
  }

  // Step 2: Reverse geocode to get the city name using a secure client
  if (WiFi.status() == WL_CONNECTED) {
    HTTPClient http;
    WiFiClientSecure client;
    client.setInsecure(); // For testing only; in production, properly handle certificates.

    String url = "https://maps.googleapis.com/maps/api/geocode/json?latlng=" +
             String(latitude, 6) + "," + String(longitude, 6) +
             "&result_type=locality" +
             "&key=" + GOOGLE_API_KEY;

    Serial.println("Reverse Geocode URL: " + url);
    
    http.begin(client, url);
    http.addHeader("User-Agent", "ESP8266HTTPClient");
    http.addHeader("Accept-Encoding", "identity");  // Force uncompressed response
    http.addHeader("Accept", "application/json");     // Expect JSON
    http.setTimeout(20000); // Set timeout to 20 seconds
    Serial.println("Sending reverse geocode GET request...");
    int httpCode = http.GET();
    Serial.println("HTTP GET code: " + String(httpCode));

    String payload;
    if (httpCode > 0) {
      // Try to get the response as a string first.
      payload = http.getString();
      Serial.println("Geocode payload (via getString):");
      Serial.println(payload);
      
      // If getString() returns an empty string, try reading manually from the stream.
      if (payload.length() == 0) {
        Serial.println("Payload empty, reading from stream manually...");
        WiFiClient* stream = http.getStreamPtr();
        payload = "";
        unsigned long startTime = millis();
        while ((client.connected() || client.available()) && (millis() - startTime < 20000)) {
          while (client.available()) {
            payload += char(client.read());
            yield();  // This feeds the watchdog
            startTime = millis(); // Reset timeout when data is received
          }
          delay(10);
        }

        while ((client.connected() || client.available()) && (millis() - startTime < 20000)) {
          int avail = stream->available();
          if (avail > 0) {
            startTime = millis(); // Reset timeout when data is received
            while (avail--) {
              payload += char(stream->read());
            }
          }
          delay(10);
        }
        Serial.println("Geocode payload (from manual read):");
        Serial.println(payload);
      }
      
      // Use the extraction function (or JSON parsing if you prefer)
      city = extractCity(payload);
      if (city != "") {
        Serial.println("Extracted city (by string search): " + city);
      } else {
        Serial.println("Failed to extract city using string search.");
      }
    } else {
      Serial.println("HTTP GET error (reverse geocode): " + String(httpCode));
    }
    http.end();
  } else {
    Serial.println("WiFi not connected, cannot perform reverse geocoding.");
  }
}





// Fetch weather data from OpenWeatherMap and update the display
void fetchWeather() {
    if (WiFi.status() == WL_CONNECTED) {
        HTTPClient http;
        WiFiClient client;
        // URL encode the city so spaces and special characters are handled
        String encodedCity = urlencode(city);
        String url = "http://api.openweathermap.org/data/2.5/weather?q=" 
                     + encodedCity + "&appid=" + weatherApiKey + "&units=metric";
        Serial.print("Weather URL: ");
        Serial.println(url);
        
        http.begin(client, url);
        int httpCode = http.GET();
        if (httpCode > 0) {
            String payload = http.getString();
            Serial.println("Weather payload:");
            Serial.println(payload);
            
            StaticJsonDocument<1024> doc;
            DeserializationError error = deserializeJson(doc, payload);
            if (!error) {
                float temp = doc["main"]["temp"];
                int tempInt = (int)(temp + 0.5);
                currentMessage = city + ": " + String(tempInt) + String((char)0xB0);
                Serial.println("Weather: " + currentMessage);
                
                refreshDisplay(); // Ensure weather stays visible
            }
        }
        http.end();
    }
}


void updateInternalTime() {
    static int lastDisplayedMinute = -1;
    // Calculate the current internal time using the base time and elapsed milliseconds
    unsigned long currentMillis = millis();
    currentInternalTime = baseTime + (currentMillis - baseMillis) / 1000;
    
    // Convert the internal time to a readable format
    struct tm* timeinfo = localtime(&currentInternalTime);
    
    // Check if the minute has changed since the last update
    if (timeinfo->tm_min != lastDisplayedMinute) {
        lastDisplayedMinute = timeinfo->tm_min;
        showTime();  // showTime() remains unchanged, but now uses currentInternalTime
    }
}


// Retrieve the current time via NTP and update the display
void showTime() {
    struct tm* timeinfo = localtime(&currentInternalTime);
    char timeStr[6];
    strftime(timeStr, sizeof(timeStr), "%H:%M", timeinfo);
    currentMessage = String(timeStr);
    refreshDisplay();
}


// Refresh the display with the current mode's content
void refreshDisplay() {
    display.displayClear();

    if (currentFunctionIndex == 0) {  // ✅ Weather Mode → Scroll Text
        display.displayText(currentMessage.c_str(), PA_CENTER, 100, 0, PA_SCROLL_LEFT, PA_SCROLL_LEFT);
        display.displayReset();
    } else {  // ✅ Time Mode → Static Text
        display.displayText(currentMessage.c_str(), PA_CENTER, 100, 0, PA_NO_EFFECT, PA_NO_EFFECT);
        display.displayReset();
    }
}
