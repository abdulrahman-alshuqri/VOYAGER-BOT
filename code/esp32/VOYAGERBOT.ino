/*
 * ═══════════════════════════════════════════════════════════════
 *  VOYAGERBOT V1.0 - Smart LuggageRobot 🧳
 * ═══════════════════════════════════════════════════════════════
 *  Enhanced Anti-Theft System with Advanced Features
 * 
 *  🎯 COMPLETE FEATURE LIST:
 *  ✓ Remote alarm activation (whitelisted numbers)
 *  ✓ Auto-answer whitelisted calls (30 seconds)
 *  ✓ GPS location in ALL alerts
 *  ✓ Change owner number via SMS/Bluetooth
 *  ✓ GPS geofencing (10m-5km radius)
 *  ✓ 120dB siren control (ACTIVE-LOW RELAY)
 *  ✓ Bluetooth Serial commands (line buffered)
 *  ✓ SMS commands (complete message processing)
 *  ✓ Raspberry Pi integration
 *  ✓ Persistent storage (EEPROM)
 * 
 *  📱 OWNER: Change with 'n +91XXXXXXXXXX'
 *  🔔 TRIGGER LIST: Whitelisted numbers activate alarm via call
 *  📍 GEOFENCING: Set safe zone, get alerts on violation
 * 
 *  ⚠️  HARDWARE NOTE: Using ACTIVE-LOW relay module
 *      - Relay activates when pin is LOW
 *      - Relay deactivates when pin is HIGH
 * 
 *  Author: Voyager Team
 *  Version: 1.0 LuggageRobot Edition (NPN Transistor + Active-Low Relay)
 *  Date: 2025
 * ═══════════════════════════════════════════════════════════════
 */

#include <BluetoothSerial.h>
#include <EEPROM.h>
#include <math.h>

// ═════════════════ CONFIGURATION ═════════════════
#define OK "OK"
#define AT "AT"

String gsm_response = "";
String phone_number = "+919309880045";  // Default owner - change this!

// Hardware Serial for GSM (EC200U module)
#define GSM_RX 16
#define GSM_TX 17

// Raspberry Pi Serial
#define RPI_RX 20
#define RPI_TX 21

// Buzzer/Siren Pin (ACTIVE-LOW RELAY)
// ⚠️  LOW = Alarm ON, HIGH = Alarm OFF
#define BUZZER_PIN 2

BluetoothSerial SerialBT;

// ═════════════════ STATE VARIABLES ═════════════════
bool alarm_active = false;
bool is_ringing = false;
bool call_handled = false;
bool call_answered = false;

unsigned long current_time = 0;
unsigned long last_gps_time = 0;
unsigned long call_start_time = 0;
unsigned long call_answer_time = 0;
unsigned long last_geofence_check = 0;

const unsigned long GPS_INTERVAL = 1800000;           // 30 minutes
const unsigned long GEOFENCE_CHECK_INTERVAL = 60000;  // 1 minute
const unsigned long CALL_DURATION = 30000;            // 30 seconds

String current_caller = "";
String call_data_buffer = "";
String bt_input_buffer = "";  // Bluetooth Serial line buffer
String serial_input_buffer = ""; // Serial line buffer

// ═════════════════ TRIGGER LIST SYSTEM ═════════════════
#define MAX_WHITELIST 10
String whitelist[MAX_WHITELIST];
int whitelist_count = 0;

// ═════════════════ GEOFENCING SYSTEM ═════════════════
struct Geofence {
    bool enabled;
    double center_lat;
    double center_lon;
    double radius_meters;
    bool violation_sent;  // Prevent spam during single violation
} geofence;

// ═════════════════ EEPROM ADDRESSES ═════════════════
#define EEPROM_SIZE 512
#define GEOFENCE_ADDR 0
#define WHITELIST_ADDR 100
#define OWNER_NUMBER_ADDR 300

// ═════════════════ FUNCTION DECLARATIONS ═════════════════
void logBoth(String message);
void sendToRPi(String message);
bool getResponse(String cmd, String response, int timeout);
void sendSMS(String number, String sms);
void sendSMSWithLocation(String number, String sms);
bool connectGSM(void);
void initializeGSM(void);
void initializeGPS(void);
String getGPSLocation(void);
String getGPSLocationString(void);
void getCurrentGPSCoordinates(double &lat, double &lon);
void makeCall(String number);
void hangUpCall(void);
void answerCall(void);
void handleIncomingCall(String call_data);
void handleIncomingSMS(String sms_data);
void handleRPiCommand(String cmd);
void processCommand(char cmd);
void processBTCommand(String cmd);
void processSMSCommand(String cmd, String sender);
void showHelp(void);
String getHelpSMS(void);
String getWelcomeMessage(void);
void buzzerOn(void);
void buzzerOff(void);
void testAlarm(void);

// Owner number functions
void loadOwnerNumber(void);
void saveOwnerNumber(void);
void changeOwnerNumber(String new_number, String requester);

// Trigger list functions
void initWhitelist(void);
void loadWhitelist(void);
void saveWhitelist(void);
bool isWhitelisted(String number);
void addToWhitelist(String number);
void removeFromWhitelist(String number);
void listWhitelist(void);
void clearWhitelist(void);

// Geofencing functions
void initGeofence(void);
void loadGeofence(void);
void saveGeofence(void);
void setGeofence(double lat, double lon, double radius);
void disableGeofence(void);
void checkGeofence(void);
double calculateDistance(double lat1, double lon1, double lat2, double lon2);
void handleGeofenceViolation(double current_lat, double current_lon, double distance);

// ═══════════════════════════════════════════════════════════════
//  SETUP
// ═══════════════════════════════════════════════════════════════

void setup() {
    Serial.begin(115200);
    Serial2.begin(115200, SERIAL_8N1, GSM_RX, GSM_TX);
    Serial1.begin(115200, SERIAL_8N1, RPI_RX, RPI_TX);
    
    // ⚠️  CRITICAL: Initialize relay pin HIGH (alarm OFF)
    // Active-low relay: HIGH = OFF, LOW = ON
    pinMode(BUZZER_PIN, OUTPUT);
    digitalWrite(BUZZER_PIN, LOW);  // Transistor OFF → Relay OFF ✅
    Serial.println("⚡ NPN Transistor + Active-Low Relay: Pin initialized LOW (Alarm OFF)");
    
    // Initialize EEPROM
    EEPROM.begin(EEPROM_SIZE);
    
    // Load owner number first
    loadOwnerNumber();
    
    // Initialize whitelist and geofence
    initWhitelist();
    initGeofence();
    
    if (!SerialBT.begin("VOYAGERBOT V1.0")) {
        Serial.println("❌ Bluetooth failed!");
    } else {
        Serial.println("✓ Bluetooth: VOYAGERBOT V1.0");
        SerialBT.println("\n╔════════════════════════════════════╗");
        SerialBT.println("║  VOYAGERBOT V1.0 - LuggageRobot   ║");
        SerialBT.println("╚════════════════════════════════════╝");
        SerialBT.println("Hey there It's VOYAGERBOT -_<");
        SerialBT.println("your smart LuggageRobot 🧳");
        SerialBT.println("\nType 'h' and press Enter for help");
    }
    
    Serial1.println("ESP32:CONNECTED");
    delay(100);
    
    logBoth("GSM Initializing...");
    initializeGSM();
    
    logBoth("Waiting for GSM...");
    int retry = 0;
    while (!getResponse(AT, OK, 5000) && retry < 10) {
        delay(200);
        retry++;
    }
    logBoth("✓ GSM Ready!");
    
    if (connectGSM()) {
        logBoth("✓ GSM Connected!");
        sendToRPi("GSM:CONNECTED");
    }
    
    initializeGPS();
    delay(5000);  // Wait for system stabilization before sending SMS
    sendSMS(phone_number, getWelcomeMessage());
    
    SerialBT.println("\n═══ SYSTEM INFORMATION ═══");
    SerialBT.println("📱 Owner: " + phone_number);
    SerialBT.println("🔔 Trigger List: " + String(whitelist_count) + " numbers");
    SerialBT.println("📍 Geofence: " + String(geofence.enabled ? "ENABLED" : "DISABLED"));
    if (geofence.enabled) {
        SerialBT.println("   Radius: " + String(geofence.radius_meters, 0) + "m");
    }
    SerialBT.println("⚠️  Relay: Active-Low (LOW=ON, HIGH=OFF)");
    SerialBT.println("═════════════════════════\n");
    
    logBoth("🚀 System Ready!");
    sendToRPi("SYSTEM:READY");
}

// ═══════════════════════════════════════════════════════════════
//  MAIN LOOP
// ═══════════════════════════════════════════════════════════════

void loop() {
    // ═══ Serial Monitor Input (Line Buffered) ═══
    if (Serial.available()) {
        char c = Serial.read();
        
        if (c == '\n' || c == '\r') {
            if (serial_input_buffer.length() > 0) {
                serial_input_buffer.trim();
                serial_input_buffer.toLowerCase();
                
                if (serial_input_buffer.length() > 1) {
                    processBTCommand(serial_input_buffer);
                } else if (serial_input_buffer.length() == 1) {
                    processCommand(serial_input_buffer[0]);
                }
                
                serial_input_buffer = "";
            }
        } else {
            serial_input_buffer += c;
        }
    }
    
    // ═══ Bluetooth Serial Input (Line Buffered) ═══
    if (SerialBT.available()) {
        char btCmd = SerialBT.read();
        
        if (btCmd == '\n' || btCmd == '\r') {
            if (bt_input_buffer.length() > 0) {
                bt_input_buffer.trim();
                bt_input_buffer.toLowerCase();
                
                if (bt_input_buffer.length() > 1) {
                    processBTCommand(bt_input_buffer);
                } else if (bt_input_buffer.length() == 1) {
                    processCommand(bt_input_buffer[0]);
                }
                
                bt_input_buffer = "";
            }
        } else {
            bt_input_buffer += btCmd;
            SerialBT.print(btCmd);  // Echo for user feedback
        }
    }
    
    // ═══ Raspberry Pi Commands ═══
    if (Serial1.available()) {
        String rpiCommand = Serial1.readStringUntil('\n');
        rpiCommand.trim();
        if (rpiCommand.length() > 0) {
            logBoth("RPi CMD: " + rpiCommand);
            handleRPiCommand(rpiCommand);
        }
    }
    
    // ═══ Auto-Hangup After 30 Seconds ═══
    if (call_answered && (millis() - call_answer_time >= CALL_DURATION)) {
        logBoth("⏱ 30 seconds elapsed - hanging up");
        hangUpCall();
        call_answered = false;
    }
    
    // ═══ GSM Response Processing ═══
    if (Serial2.available()) {
        gsm_response = Serial2.readString();
        gsm_response.trim();
        
        if (gsm_response.length() > 0) {
            Serial.println("┌─── GSM Data ───");
            Serial.println(gsm_response);
            Serial.println("└────────────────");
            
            // Handle incoming SMS
            if (gsm_response.indexOf("+CMT:") >= 0) {
                handleIncomingSMS(gsm_response);
            }
            
            // Handle incoming calls
            if (gsm_response.indexOf("RING") >= 0 || gsm_response.indexOf("+CLIP:") >= 0) {
                if (!is_ringing && !call_handled) {
                    call_data_buffer = gsm_response;
                    is_ringing = true;
                    call_start_time = millis();
                } else if (is_ringing && !call_handled) {
                    call_data_buffer += "\n" + gsm_response;
                }
                
                if (is_ringing && !call_handled && 
                    (call_data_buffer.indexOf("+CLIP:") >= 0 || (millis() - call_start_time > 2000))) {
                    handleIncomingCall(call_data_buffer);
                    call_handled = true;
                }
            }
            
            // Handle call end
            if (gsm_response.indexOf("NO CARRIER") >= 0 || 
                gsm_response.indexOf("BUSY") >= 0) {
                if (is_ringing || call_answered) {
                    logBoth("📞 Call ended");
                    buzzerOff();
                    is_ringing = false;
                    call_handled = false;
                    call_answered = false;
                    current_caller = "";
                    call_data_buffer = "";
                    sendToRPi("EVENT:CALL_ENDED");
                }
            }
        }
    }
    
    // ═══ Auto GPS Update (Every 30 Minutes) ═══
    if (millis() - last_gps_time >= GPS_INTERVAL) {
        last_gps_time = millis();
        logBoth("📡 Auto GPS Update");
        String location = getGPSLocation();
        
        if (location.length() > 10 && location.indexOf("not fixed") < 0) {
            int latStart = location.indexOf("Lat: ") + 5;
            int latEnd = location.indexOf(",", latStart);
            int lonStart = location.indexOf("Lon: ") + 5;
            
            String lat = location.substring(latStart, latEnd);
            String lon = location.substring(lonStart);
            lon.trim();
            
            String sms = "📡 Auto GPS Update:\n" + location + "\n🗺️ Map: https://maps.google.com/?q=" + lat + "," + lon;
            sendSMS(phone_number, sms);
            sendToRPi("GPS_UPDATE:" + location);
        }
    }
    
    // ═══ Geofence Check (Every 1 Minute) ═══
    if (geofence.enabled && (millis() - last_geofence_check >= GEOFENCE_CHECK_INTERVAL)) {
        last_geofence_check = millis();
        checkGeofence();
    }
}

// ═══════════════════════════════════════════════════════════════
//  HELPER FUNCTIONS
// ═══════════════════════════════════════════════════════════════

String getWelcomeMessage() {
    String msg = "Hey there It's VOYAGERBOT -_<\n";
    msg += "your smart LuggageRobot 🧳\n";
    msg += "📱 Owner: " + phone_number;
    msg += "\n🔔 Triggers: " + String(whitelist_count) + " numbers\n\n";
    msg += "Send 'h' for help";
    return msg;
}

String getHelpSMS() {
    String help = "🧳 VOYAGERBOT V1.0 COMMANDS:\n\n";
    help += "📡 BASIC:\n";
    help += "g - GPS location\n";
    help += "s - System status\n";
    help += "a - Test alarm\n";
    help += "b - Buzzer ON\n";
    help += "o - Buzzer OFF\n";
    help += "c - Call owner\n";
    help += "x - Hang up call\n";
    help += "h - This help\n\n";
    help += "👤 OWNER:\n";
    help += "n +91XXX - Change owner\n\n";
    help += "🔔 TRIGGER LIST:\n";
    help += "t list - Show all\n";
    help += "t add +91XXX - Add\n";
    help += "t del +91XXX - Remove\n\n";
    help += "📍 GEOFENCE:\n";
    help += "f set [radius] - Set\n";
    help += "f radius <m> - Adjust\n";
    help += "f status - Check\n";
    help += "f off - Disable";
    return help;
}

// ═══════════════════════════════════════════════════════════════
//  OWNER NUMBER FUNCTIONS
// ═══════════════════════════════════════════════════════════════

void loadOwnerNumber() {
    char buffer[20];
    for (int i = 0; i < 20; i++) {
        buffer[i] = EEPROM.read(OWNER_NUMBER_ADDR + i);
        if (buffer[i] == '\0') break;
    }
    
    String loaded_number = String(buffer);
    
    if (loaded_number.length() >= 10 && loaded_number.startsWith("+")) {
        phone_number = loaded_number;
        logBoth("✓ Owner number loaded: " + phone_number);
    } else {
        saveOwnerNumber();
        logBoth("✓ Owner number initialized: " + phone_number);
    }
}

void saveOwnerNumber() {
    for (int i = 0; i < 20; i++) {
        if (i < phone_number.length()) {
            EEPROM.write(OWNER_NUMBER_ADDR + i, phone_number[i]);
        } else {
            EEPROM.write(OWNER_NUMBER_ADDR + i, '\0');
            break;
        }
    }
    EEPROM.commit();
    logBoth("💾 Owner number saved to EEPROM");
}

void changeOwnerNumber(String new_number, String requester) {
    // Validate number format
    if (new_number.length() < 10 || !new_number.startsWith("+")) {
        logBoth("❌ Invalid number format. Use: +91XXXXXXXXXX");
        sendSMS(requester, "❌ Invalid format. Use: n +91XXXXXXXXXX");
        return;
    }
    
    // Security check - only owner or whitelisted can change
    if (requester != phone_number && !isWhitelisted(requester)) {
        logBoth("❌ Unauthorized: " + requester);
        sendSMS(requester, "❌ Unauthorized. Only owner can change number.");
        return;
    }
    
    String old_number = phone_number;
    phone_number = new_number;
    
    // Remove old number from whitelist
    removeFromWhitelist(old_number);
    
    // Add new number to whitelist
    addToWhitelist(new_number);
    
    // Save to EEPROM
    saveOwnerNumber();
    
    logBoth("✓ Owner number changed!");
    logBoth("  Old: " + old_number);
    logBoth("  New: " + new_number);
    
    // Send ONE comprehensive message to new owner (with GPS)
    String welcomeMsg = "Hey there It's VOYAGERBOT -_<\n";
    welcomeMsg += "your smart LuggageRobot 🧳\n\n";
    welcomeMsg += "✓ You are now the OWNER!\n\n";
    welcomeMsg += "Old owner: " + old_number + "\n";
    welcomeMsg += "New owner: " + new_number + "\n\n";
    welcomeMsg += "FEATURES:\n";
    welcomeMsg += "✓ Remote Alarm Activation\n";
    welcomeMsg += "✓ Auto-Answer Calls (30s)\n";
    welcomeMsg += "✓ GPS Tracking\n";
    welcomeMsg += "✓ Geofencing Protection\n\n";
    welcomeMsg += "🔔 Triggers: " + String(whitelist_count) + " numbers\n\n";
    welcomeMsg += "Send 'h' for help";
    
    sendSMSWithLocation(new_number, welcomeMsg);
    logBoth("📱 Welcome SMS sent to new owner");
    
    // Notify old owner
    if (old_number != new_number) {
        sendSMS(old_number, "⚠️ ALERT: Owner number changed to: " + new_number + "\n\nIf this wasn't you, contact the new owner immediately!");
        logBoth("📱 Notification sent to old owner");
    }
}

// ═══════════════════════════════════════════════════════════════
//  TRIGGER LIST FUNCTIONS
// ═══════════════════════════════════════════════════════════════

void initWhitelist() {
    loadWhitelist();
    
    if (!isWhitelisted(phone_number)) {
        addToWhitelist(phone_number);
    }
    
    logBoth("✓ Trigger List: " + String(whitelist_count) + " numbers loaded");
}

void loadWhitelist() {
    whitelist_count = EEPROM.read(WHITELIST_ADDR);
    
    if (whitelist_count > MAX_WHITELIST) {
        whitelist_count = 0;
    }
    
    for (int i = 0; i < whitelist_count; i++) {
        int addr = WHITELIST_ADDR + 1 + (i * 20);
        char buffer[20];
        for (int j = 0; j < 20; j++) {
            buffer[j] = EEPROM.read(addr + j);
            if (buffer[j] == '\0') break;
        }
        whitelist[i] = String(buffer);
    }
}

void saveWhitelist() {
    EEPROM.write(WHITELIST_ADDR, whitelist_count);
    
    for (int i = 0; i < whitelist_count; i++) {
        int addr = WHITELIST_ADDR + 1 + (i * 20);
        for (int j = 0; j < 20; j++) {
            if (j < whitelist[i].length()) {
                EEPROM.write(addr + j, whitelist[i][j]);
            } else {
                EEPROM.write(addr + j, '\0');
                break;
            }
        }
    }
    
    EEPROM.commit();
}

bool isWhitelisted(String number) {
    for (int i = 0; i < whitelist_count; i++) {
        if (whitelist[i] == number) {
            return true;
        }
        // Check without country code (last 10 digits)
        if (number.length() > 10 && whitelist[i].length() > 10) {
            if (number.substring(number.length() - 10) == whitelist[i].substring(whitelist[i].length() - 10)) {
                return true;
            }
        }
    }
    return false;
}

void addToWhitelist(String number) {
    // Validate phone number format
    if (!isValidPhoneNumber(number)) {
        logBoth("❌ Invalid phone number format: " + number);
        logBoth("   Format: +[country code][number] (e.g., +919876543210)");
        return;
    }
    
    if (whitelist_count >= MAX_WHITELIST) {
        logBoth("❌ Trigger list full! (" + String(MAX_WHITELIST) + " max)");
        return;
    }
    
    if (isWhitelisted(number)) {
        logBoth("⚠️ Already in trigger list: " + number);
        return;
    }
    
    whitelist[whitelist_count] = number;
    whitelist_count++;
    saveWhitelist();
    
    logBoth("✓ Added to trigger list: " + number);
    
    // Send notification SMS to newly added number
    String notification = "✓ Added to VOYAGERBOT! 🧳\n\n";
    notification += "You're now authorized to:\n";
    notification += "• Call device to activate alarm\n";
    notification += "• Send SMS commands\n";
    notification += "• Check GPS location\n\n";
    notification += "Owner: " + phone_number + "\n\n";
    notification += "Send 'h' for help";
    
    sendSMS(number, notification);
    logBoth("📱 Welcome SMS sent to: " + number);
}

void removeFromWhitelist(String number) {
    int index = -1;
    for (int i = 0; i < whitelist_count; i++) {
        if (whitelist[i] == number) {
            index = i;
            break;
        }
    }
    
    if (index == -1) {
        logBoth("⚠️ Not in trigger list: " + number);
        return;
    }
    
    // Shift array
    for (int i = index; i < whitelist_count - 1; i++) {
        whitelist[i] = whitelist[i + 1];
    }
    whitelist_count--;
    saveWhitelist();
    
    logBoth("✓ Removed from trigger list: " + number);
}

void listWhitelist() {
    logBoth("\n╔═══ TRIGGER LIST (" + String(whitelist_count) + ") ═══╗");
    logBoth("These numbers activate alarm via call:");
    for (int i = 0; i < whitelist_count; i++) {
        logBoth("  " + String(i + 1) + ". " + whitelist[i]);
    }
    logBoth("╚═════════════════════════════╝\n");
}

void clearWhitelist() {
    whitelist_count = 0;
    saveWhitelist();
    logBoth("✓ Trigger list cleared");
    addToWhitelist(phone_number);  // Keep owner
}

// ═══════════════════════════════════════════════════════════════
//  GEOFENCING FUNCTIONS
// ═══════════════════════════════════════════════════════════════

void initGeofence() {
    loadGeofence();
    
    if (geofence.enabled) {
        logBoth("✓ Geofence ENABLED");
        logBoth("  Center: " + String(geofence.center_lat, 6) + ", " + String(geofence.center_lon, 6));
        logBoth("  Radius: " + String(geofence.radius_meters) + "m");
    } else {
        logBoth("○ Geofence DISABLED");
    }
}

void loadGeofence() {
    EEPROM.get(GEOFENCE_ADDR, geofence);
    
    // Validate data
    if (isnan(geofence.center_lat) || isnan(geofence.center_lon) || 
        geofence.radius_meters <= 0 || geofence.radius_meters > 100000) {
        geofence.enabled = false;
        geofence.violation_sent = false;
    }
}

void saveGeofence() {
    EEPROM.put(GEOFENCE_ADDR, geofence);
    EEPROM.commit();
}

void setGeofence(double lat, double lon, double radius) {
    geofence.enabled = true;
    geofence.center_lat = lat;
    geofence.center_lon = lon;
    geofence.radius_meters = radius;
    geofence.violation_sent = false;  // Reset violation flag
    saveGeofence();
    
    logBoth("✓ Geofence SET");
    logBoth("  Center: " + String(lat, 6) + ", " + String(lon, 6));
    logBoth("  Radius: " + String(radius, 0) + "m");
}

void disableGeofence() {
    geofence.enabled = false;
    geofence.violation_sent = false;
    saveGeofence();
    logBoth("○ Geofence DISABLED");
}

void checkGeofence() {
    if (!geofence.enabled) return;
    
    double current_lat, current_lon;
    getCurrentGPSCoordinates(current_lat, current_lon);
    
    if (isnan(current_lat) || isnan(current_lon)) {
        return; // GPS not fixed
    }
    
    double distance = calculateDistance(
        geofence.center_lat, geofence.center_lon,
        current_lat, current_lon
    );
    
    logBoth("📍 Geofence check: " + String(distance, 1) + "m from center");
    
    if (distance > geofence.radius_meters) {
        // Outside boundary
        if (!geofence.violation_sent) {
            handleGeofenceViolation(current_lat, current_lon, distance);
            geofence.violation_sent = true;
            saveGeofence();
        }
    } else {
        // Inside boundary - reset violation flag
        if (geofence.violation_sent) {
            geofence.violation_sent = false;
            saveGeofence();
            logBoth("✓ Back inside geofence boundary");
        }
    }
}

double calculateDistance(double lat1, double lon1, double lat2, double lon2) {
    // Haversine formula for distance calculation
    const double R = 6371000; // Earth radius in meters
    
    double dLat = (lat2 - lat1) * PI / 180.0;
    double dLon = (lon2 - lon1) * PI / 180.0;
    
    double a = sin(dLat/2) * sin(dLat/2) +
               cos(lat1 * PI / 180.0) * cos(lat2 * PI / 180.0) *
               sin(dLon/2) * sin(dLon/2);
    
    double c = 2 * atan2(sqrt(a), sqrt(1-a));
    double distance = R * c;
    
    return distance;
}

void handleGeofenceViolation(double current_lat, double current_lon, double distance) {
    logBoth("🚨 GEOFENCE VIOLATION! 🚨");
    logBoth("  Distance: " + String(distance, 1) + "m");
    
    // Activate alarm
    buzzerOn();
    
    // Send SMS alert with location
    String alert = "🚨 GEOFENCE VIOLATION!\n\n";
    alert += "Moved " + String(distance, 0) + "m from safe zone\n";
    alert += "Limit: " + String(geofence.radius_meters, 0) + "m\n\n";
    alert += "📍 Current Location:\n";
    alert += String(current_lat, 6) + ", " + String(current_lon, 6) + "\n\n";
    alert += "🗺️ Map: https://maps.google.com/?q=" + String(current_lat, 6) + "," + String(current_lon, 6);
    
    sendSMS(phone_number, alert);
    sendToRPi("GEOFENCE:VIOLATION:" + String(distance));
    
    // Keep alarm on for 30 seconds
    delay(30000);
    buzzerOff();
}

void getCurrentGPSCoordinates(double &lat, double &lon) {
    Serial2.println("AT+QGPSLOC=2");
    delay(3000);
    
    String response = "";
    while (Serial2.available()) {
        response += (char)Serial2.read();
    }
    
    if (response.indexOf("+QGPSLOC:") >= 0) {
        int start = response.indexOf(":") + 2;
        String data = response.substring(start);
        
        int comma1 = data.indexOf(',');
        int comma2 = data.indexOf(',', comma1 + 1);
        int comma3 = data.indexOf(',', comma2 + 1);
        
        if (comma1 > 0 && comma2 > 0 && comma3 > 0) {
            String latStr = data.substring(comma1 + 1, comma2);
            String lonStr = data.substring(comma2 + 1, comma3);
            
            lat = latStr.toDouble();
            lon = lonStr.toDouble();
            return;
        }
    }
    
    lat = NAN;
    lon = NAN;
}

String getGPSLocationString() {
    double lat, lon;
    getCurrentGPSCoordinates(lat, lon);
    
    if (!isnan(lat) && !isnan(lon)) {
        String location = "📍 Lat: " + String(lat, 6) + ", Lon: " + String(lon, 6);
        location += "\n🗺️ Map: https://maps.google.com/?q=" + String(lat, 6) + "," + String(lon, 6);
        return location;
    }
    
    return "GPS not fixed";
}

// ═══════════════════════════════════════════════════════════════
//  CALL HANDLING
// ═══════════════════════════════════════════════════════════════

void answerCall() {
    Serial2.println("ATA");
    delay(1000);
    logBoth("📞 Call answered");
}

void handleIncomingCall(String call_data) {
    logBoth("\n╔═══ INCOMING CALL ═══╗");
    
    // Extract caller ID
    int phoneStart = call_data.indexOf("+CLIP: \"") + 8;
    int phoneEnd = call_data.indexOf("\"", phoneStart);
    
    String caller = "";
    if (phoneStart > 7 && phoneEnd > phoneStart) {
        caller = call_data.substring(phoneStart, phoneEnd);
    } else {
        caller = "Hidden";
    }
    
    current_caller = caller;
    logBoth("  Caller: " + caller);
    
    // CHECK TRIGGER LIST
    if (isWhitelisted(caller)) {
        logBoth("  Status: ✓ WHITELISTED");
        logBoth("╚════════════════════╝");
        logBoth("\n🚨 REMOTE ALARM ACTIVATED!");
        logBoth("  Triggered by: " + caller);
        
        // Answer the call
        answerCall();
        call_answered = true;
        call_answer_time = millis();
        
        // Activate alarm immediately
        buzzerOn();
        
        // Get GPS location
        String location = getGPSLocationString();
        
        // Send notification with location
        String alert = "🚨 ALARM REMOTELY ACTIVATED!\n\n";
        alert += "Triggered by: " + caller + "\n\n";
        alert += location;
        
        sendSMS(phone_number, alert);
        sendToRPi("EVENT:ALARM_TRIGGERED:" + caller);
        
        logBoth("⏱️ Call will auto-hangup in 30 seconds");
        
    } else {
        logBoth("  Status: ❌ UNKNOWN");
        logBoth("╚════════════════════╝");
        logBoth("Call rejected (no alarm)");
        
        // Reject immediately
        delay(1000);
        hangUpCall();
        
        sendToRPi("EVENT:CALL_REJECTED:" + caller);
        
        is_ringing = false;
        call_handled = false;
        current_caller = "";
        call_data_buffer = "";
    }
}

// ═══════════════════════════════════════════════════════════════
//  SMS HANDLING
// ═══════════════════════════════════════════════════════════════

void sendSMSWithLocation(String number, String message) {
    String location = getGPSLocationString();
    String sms = message + "\n\n" + location;
    sendSMS(number, sms);
}

void handleIncomingSMS(String sms_data) {
    int phoneStart = sms_data.indexOf("+CMT: \"") + 7;
    int phoneEnd = sms_data.indexOf("\"", phoneStart);
    
    String sender = "";
    String message = "";
    
    if (phoneStart > 6 && phoneEnd > phoneStart) {
        sender = sms_data.substring(phoneStart, phoneEnd);
        int msgStart = sms_data.indexOf('\n', phoneEnd) + 1;
        message = sms_data.substring(msgStart);
        message.trim();
        
        logBoth("\n╔═══ INCOMING SMS ═══╗");
        logBoth("  From: " + sender);
        logBoth("  Msg: " + message);
        
        // 🔒 SECURITY CHECK - Only whitelisted numbers can send commands
        if (!isWhitelisted(sender)) {
            logBoth("  Status: ❌ UNAUTHORIZED");
            logBoth("╚═══════════════════╝");
            logBoth("⚠️ SMS rejected from unknown number: " + sender);
            sendToRPi("SMS_REJECTED:" + sender);
            // Silently ignore - no response to unauthorized numbers
            return;
        }
        
        logBoth("  Status: ✓ AUTHORIZED");
        logBoth("╚═══════════════════╝");
        
        sendToRPi("SMS_RECEIVED:" + sender + ":" + message);
        
        // Process the command
        processSMSCommand(message, sender);
    }
}

void processSMSCommand(String cmd, String sender) {
    cmd.toLowerCase();
    cmd.trim();
    
    // ═══ GPS Location ═══
    if (cmd == "g") {
        String location = getGPSLocation();
        if (location.indexOf("Lat:") >= 0) {
            int latStart = location.indexOf("Lat: ") + 5;
            int latEnd = location.indexOf(",", latStart);
            int lonStart = location.indexOf("Lon: ") + 5;
            String lat = location.substring(latStart, latEnd);
            String lon = location.substring(lonStart);
            lon.trim();
            sendSMS(sender, "📍 GPS Location:\n" + location + "\n\n🗺️ Map: https://maps.google.com/?q=" + lat + "," + lon);
        } else {
            sendSMS(sender, "❌ GPS unavailable. Please wait for GPS fix.");
        }
    }
    
    // ═══ Change Owner Number ═══
    else if (cmd.startsWith("n ")) {
        String new_number = cmd.substring(2);
        new_number.trim();
        changeOwnerNumber(new_number, sender);
    }
    
    // ═══ Trigger List Commands ═══
    else if (cmd.startsWith("t ")) {
        if (cmd == "t list") {
            String list = "🔔 Trigger List (" + String(whitelist_count) + "):\n\n";
            list += "These numbers activate alarm:\n";
            for (int i = 0; i < whitelist_count; i++) {
                list += String(i+1) + ". " + whitelist[i] + "\n";
            }
            sendSMS(sender, list);
        }
        else if (cmd.startsWith("t add ")) {
            String number = cmd.substring(6);
            number.trim();
            
            if (!isValidPhoneNumber(number)) {
                sendSMS(sender, "❌ Invalid phone number!\n\nFormat: t add +[country][number]\nExample: t add +919876543210");
                return;
            }
            
            addToWhitelist(number);
            sendSMS(sender, "✓ Added to trigger list:\n" + number + "\n\nWelcome SMS sent to user.");
        }
        else if (cmd.startsWith("t del ")) {
            String number = cmd.substring(6);
            number.trim();
            removeFromWhitelist(number);
            sendSMS(sender, "✓ Removed from trigger list:\n" + number);
        }
        else if (cmd == "t clear") {
            clearWhitelist();
            sendSMS(sender, "✓ Trigger list cleared\n(Owner kept in list)");
        }
        else {
            sendSMS(sender, "Trigger commands:\nt list - Show all\nt add +91XXX - Add\nt del +91XXX - Remove\nt clear - Clear all");
        }
    }
    
    // ═══ Geofence Commands ═══
    else if (cmd.startsWith("f ")) {
        if (cmd == "f set") {
            double lat, lon;
            getCurrentGPSCoordinates(lat, lon);
            
            if (!isnan(lat) && !isnan(lon)) {
                setGeofence(lat, lon, 100.0);
                sendSMS(sender, "✓ Geofence SET at current location\n\n" + 
                       String(lat, 6) + ", " + String(lon, 6) + "\nRadius: 100m");
            } else {
                sendSMS(sender, "❌ GPS not fixed. Please wait and try again.");
            }
        }
        else if (cmd.startsWith("f set ")) {
            String radiusStr = cmd.substring(6);
            radiusStr.trim();
            double radius = radiusStr.toDouble();
            
            if (radius >= 10 && radius <= 5000) {
                double lat, lon;
                getCurrentGPSCoordinates(lat, lon);
                
                if (!isnan(lat) && !isnan(lon)) {
                    setGeofence(lat, lon, radius);
                    sendSMS(sender, "✓ Geofence SET at current location\n\n" + 
                           String(lat, 6) + ", " + String(lon, 6) + "\nRadius: " + String(radius, 0) + "m");
                } else {
                    sendSMS(sender, "❌ GPS not fixed. Please wait and try again.");
                }
            } else {
                sendSMS(sender, "❌ Invalid radius.\nUse 10-5000 meters.\n\nExample: f set 200");
            }
        }
        else if (cmd.startsWith("f radius ")) {
            String radiusStr = cmd.substring(9);
            radiusStr.trim();
            double radius = radiusStr.toDouble();
            
            if (radius >= 10 && radius <= 5000) {
                if (geofence.enabled) {
                    geofence.radius_meters = radius;
                    saveGeofence();
                    sendSMS(sender, "✓ Geofence radius updated to " + String(radius, 0) + "m\nCenter unchanged");
                } else {
                    sendSMS(sender, "❌ Geofence not enabled.\nUse 'f set' first.");
                }
            } else {
                sendSMS(sender, "❌ Invalid radius.\nUse 10-5000 meters.\n\nExample: f radius 150");
            }
        }
        else if (cmd == "f off") {
            disableGeofence();
            sendSMS(sender, "✓ Geofence DISABLED");
        }
        else if (cmd == "f status") {
            if (geofence.enabled) {
                String status = "📍 Geofence: ENABLED\n\n";
                status += "Center:\n" + String(geofence.center_lat, 6) + ", " + String(geofence.center_lon, 6) + "\n\n";
                status += "Radius: " + String(geofence.radius_meters, 0) + "m";
                sendSMS(sender, status);
            } else {
                sendSMS(sender, "○ Geofence: DISABLED\n\nUse 'f set' to enable.");
            }
        }
        else {
            sendSMS(sender, "Geofence commands:\nf set [radius] - Set at current GPS\nf radius <m> - Change radius\nf status - Check status\nf off - Disable");
        }
    }
    
    // ═══ Buzzer Controls ═══
    else if (cmd == "b") {
        buzzerOn();
        sendSMSWithLocation(sender, "✓ Buzzer ON");
    }
    else if (cmd == "o") {
        buzzerOff();
        sendSMSWithLocation(sender, "✓ Buzzer OFF");
    }
    
    // ═══ Test Alarm ═══
    else if (cmd == "a") {
        testAlarm();
        sendSMSWithLocation(sender, "✓ Alarm test complete");
    }
    
    // ═══ Make Call ═══
    else if (cmd == "c") {
        makeCall(phone_number);
        sendSMS(sender, "📞 Calling " + phone_number + "...");
    }
    
    // ═══ Hang Up ═══
    else if (cmd == "x") {
        hangUpCall();
        sendSMS(sender, "✓ Call ended");
    }
    
    // ═══ System Status ═══
    else if (cmd == "s") {
        String status = "📊 SYSTEM STATUS\n\n";
        status += "✓ System: OK\n";
        status += "Ringing: " + String(is_ringing ? "YES" : "NO") + "\n";
        status += "Alarm: " + String(alarm_active ? "ON" : "OFF") + "\n\n";
        status += "👤 Owner: " + phone_number + "\n";
        status += "🔔 Triggers: " + String(whitelist_count) + " numbers\n";
        status += "📍 Geofence: " + String(geofence.enabled ? "ENABLED" : "DISABLED");
        if (geofence.enabled) {
            status += " (" + String(geofence.radius_meters, 0) + "m)";
        }
        sendSMSWithLocation(sender, status);
    }
    
    // ═══ Help ═══
    else if (cmd == "h") {
        sendSMS(sender, getHelpSMS());
    }
    
    // ═══ Unknown Command ═══
    else {
        sendSMS(sender, "❌ Unknown command.\n\nSend 'h' for help.");
    }
}

// ═══════════════════════════════════════════════════════════════
//  BLUETOOTH/SERIAL COMMAND PROCESSING
// ═══════════════════════════════════════════════════════════════

void processBTCommand(String cmd) {
    cmd.trim();
    cmd.toLowerCase();
    
    SerialBT.println("\n>>> Command: " + cmd);
    
    // ═══ GPS Location ═══
    if (cmd == "g") {
        String location = getGPSLocation();
        if (location.indexOf("Lat:") >= 0) {
            SerialBT.println("✓ " + location);
        }
    }
    
    // ═══ Change Owner Number ═══
    else if (cmd.startsWith("n ")) {
        String new_number = cmd.substring(2);
        new_number.trim();
        
        if (new_number.length() >= 10 && new_number.startsWith("+")) {
            String old_number = phone_number;
            phone_number = new_number;
            
            removeFromWhitelist(old_number);
            addToWhitelist(new_number);
            saveOwnerNumber();
            
            SerialBT.println("✓ Owner changed!");
            SerialBT.println("  Old: " + old_number);
            SerialBT.println("  New: " + new_number);
        } else {
            SerialBT.println("❌ Invalid format");
            SerialBT.println("Use: n +91XXXXXXXXXX");
        }
    }
    
    // ═══ Trigger List ═══
    else if (cmd.startsWith("t ")) {
        if (cmd == "t list" || cmd == "t") {
            listWhitelist();
        }
        else if (cmd.startsWith("t add ")) {
            String number = cmd.substring(6);
            number.trim();
            
            if (!isValidPhoneNumber(number)) {
                SerialBT.println("❌ Invalid phone number!");
                SerialBT.println("Format: t add +[country][number]");
                SerialBT.println("Example: t add +919876543210");
                return;
            }
            
            addToWhitelist(number);
            SerialBT.println("✓ Added: " + number);
            SerialBT.println("📱 Welcome SMS sent to user");
        }
        else if (cmd.startsWith("t del ")) {
            String number = cmd.substring(6);
            number.trim();
            removeFromWhitelist(number);
            SerialBT.println("✓ Removed: " + number);
        }
        else if (cmd == "t clear") {
            clearWhitelist();
            SerialBT.println("✓ Trigger list cleared (owner kept)");
        }
        else {
            SerialBT.println("Trigger commands:");
            SerialBT.println("  t list - Show all");
            SerialBT.println("  t add +91XXX - Add number");
            SerialBT.println("  t del +91XXX - Remove");
            SerialBT.println("  t clear - Clear all");
        }
    }
    
    // ═══ Geofence ═══
    else if (cmd.startsWith("f ")) {
        if (cmd == "f set") {
            double lat, lon;
            getCurrentGPSCoordinates(lat, lon);
            
            if (!isnan(lat) && !isnan(lon)) {
                setGeofence(lat, lon, 100.0);
                SerialBT.println("✓ Geofence set (100m radius)");
            } else {
                SerialBT.println("❌ GPS not fixed");
            }
        }
        else if (cmd.startsWith("f set ")) {
            String radiusStr = cmd.substring(6);
            radiusStr.trim();
            double radius = radiusStr.toDouble();
            
            if (radius >= 10 && radius <= 5000) {
                double lat, lon;
                getCurrentGPSCoordinates(lat, lon);
                
                if (!isnan(lat) && !isnan(lon)) {
                    setGeofence(lat, lon, radius);
                    SerialBT.println("✓ Geofence set (" + String(radius, 0) + "m)");
                } else {
                    SerialBT.println("❌ GPS not fixed");
                }
            } else {
                SerialBT.println("❌ Invalid radius (10-5000m)");
            }
        }
        else if (cmd.startsWith("f radius ")) {
            String radiusStr = cmd.substring(9);
            radiusStr.trim();
            double radius = radiusStr.toDouble();
            
            if (radius >= 10 && radius <= 5000) {
                if (geofence.enabled) {
                    geofence.radius_meters = radius;
                    saveGeofence();
                    SerialBT.println("✓ Radius updated to " + String(radius, 0) + "m");
                } else {
                    SerialBT.println("❌ Geofence not enabled");
                }
            } else {
                SerialBT.println("❌ Invalid radius (10-5000m)");
            }
        }
        else if (cmd == "f off") {
            disableGeofence();
            SerialBT.println("✓ Geofence disabled");
        }
        else if (cmd == "f status") {
            if (geofence.enabled) {
                SerialBT.println("📍 Geofence: ENABLED");
                SerialBT.println("  Center: " + String(geofence.center_lat, 6) + ", " + String(geofence.center_lon, 6));
                SerialBT.println("  Radius: " + String(geofence.radius_meters, 0) + "m");
            } else {
                SerialBT.println("○ Geofence: DISABLED");
            }
        }
        else {
            SerialBT.println("Geofence commands:");
            SerialBT.println("  f set [radius] - Set");
            SerialBT.println("  f radius <m> - Adjust");
            SerialBT.println("  f status - Check");
            SerialBT.println("  f off - Disable");
        }
    }
    
    // ═══ Buzzer Controls ═══
    else if (cmd == "b") {
        buzzerOn();
        SerialBT.println("✓ Buzzer ON");
    }
    else if (cmd == "o") {
        buzzerOff();
        SerialBT.println("✓ Buzzer OFF");
    }
    
    // ═══ Test Alarm ═══
    else if (cmd == "a") {
        SerialBT.println("Testing alarm...");
        testAlarm();
        SerialBT.println("✓ Alarm test complete");
    }
    
    // ═══ Make Call ═══
    else if (cmd == "c") {
        SerialBT.println("📞 Calling owner...");
        makeCall(phone_number);
        SerialBT.println("✓ Call initiated to: " + phone_number);
    }
    
    // ═══ Hang Up Call ═══
    else if (cmd == "x") {
        hangUpCall();
        SerialBT.println("✓ Call ended");
    }
    
    // ═══ System Status ═══
    else if (cmd == "s") {
        SerialBT.println("\n╔═══ SYSTEM STATUS ═══╗");
        SerialBT.println("✓ System: OK");
        SerialBT.println("👤 Owner: " + phone_number);
        SerialBT.println("🔔 Triggers: " + String(whitelist_count));
        SerialBT.println("📞 Ringing: " + String(is_ringing ? "YES" : "NO"));
        SerialBT.println("🚨 Alarm: " + String(alarm_active ? "ON" : "OFF"));
        SerialBT.println("📍 Geofence: " + String(geofence.enabled ? "ENABLED" : "DISABLED"));
        if (geofence.enabled) {
            SerialBT.println("   Radius: " + String(geofence.radius_meters, 0) + "m");
        }
        String location = getGPSLocationString();
        SerialBT.println("📡 " + location);
        SerialBT.println("╚═══════════════════╝\n");
    }
    
    // ═══ Help ═══
    else if (cmd == "h" || cmd == "help") {
        showHelp();
    }
    
    // ═══ List Triggers (shortcut) ═══
    else if (cmd == "t") {
        listWhitelist();
    }
    
    // ═══ Unknown Command ═══
    else {
        SerialBT.println("❌ Unknown: " + cmd);
        SerialBT.println("Type 'h' for help");
    }
}

void processCommand(char cmd) {
    cmd = tolower(cmd);
    switch(cmd) {
        case 'g': getGPSLocation(); break;
        case 't': listWhitelist(); break;
        case 'a': testAlarm(); break;
        case 'b': buzzerOn(); break;
        case 'o': buzzerOff(); break;
        case 'c': makeCall(phone_number); logBoth("📞 Calling owner..."); break;
        case 'x': hangUpCall(); logBoth("✓ Call ended"); break;
        case 'h': showHelp(); break;
        case 's': processBTCommand("s"); break;
        default: logBoth("❌ Unknown: " + String(cmd)); break;
    }
}

void showHelp() {
    SerialBT.println("\n╔════════════════════════════════════╗");
    SerialBT.println("║  VOYAGERBOT V1.0 - LuggageRobot   ║");
    SerialBT.println("╚════════════════════════════════════╝");
    SerialBT.println("\nHey there It's VOYAGERBOT -_<");
    SerialBT.println("your smart LuggageRobot 🧳\n");
    SerialBT.println("\n📡 BASIC COMMANDS:");
    SerialBT.println("  g        - GPS location");
    SerialBT.println("  s        - System status");
    SerialBT.println("  a        - Test alarm");
    SerialBT.println("  b        - Buzzer ON");
    SerialBT.println("  o        - Buzzer OFF");
    SerialBT.println("  c        - Call owner");
    SerialBT.println("  x        - Hang up call");
    SerialBT.println("  h        - This help");
    
    SerialBT.println("\n👤 OWNER NUMBER:");
    SerialBT.println("  n +91XXX - Change owner");
    SerialBT.println("  Example: n +919876543210");
    
    SerialBT.println("\n🔔 TRIGGER LIST (Remote Alarm):");
    SerialBT.println("  t list       - Show all triggers");
    SerialBT.println("  t add +91XXX - Add number");
    SerialBT.println("  t del +91XXX - Remove number");
    SerialBT.println("  t clear      - Clear all");
    
    SerialBT.println("\n📍 GEOFENCING:");
    SerialBT.println("  f set [radius] - Set at current GPS");
    SerialBT.println("  f radius <m>   - Change radius");
    SerialBT.println("  f status       - Check status");
    SerialBT.println("  f off          - Disable");
    SerialBT.println("  Examples:");
    SerialBT.println("    f set        → 100m radius");
    SerialBT.println("    f set 500    → 500m radius");
    SerialBT.println("    f radius 250 → Change to 250m");
    
    SerialBT.println("\n🚨 REMOTE ACTIVATION:");
    SerialBT.println("  • Whitelisted numbers can call");
    SerialBT.println("  • Calls auto-answer for 30 sec");
    SerialBT.println("  • Alarm activates immediately");
    SerialBT.println("  • SMS sent with GPS location");
    
    SerialBT.println("\n📱 Owner: " + phone_number);
    SerialBT.println("══════════════════════════════════════\n");
    SerialBT.println("💡 TIP: Type full commands + Enter");
    SerialBT.println("══════════════════════════════════════\n");
}

// ═══════════════════════════════════════════════════════════════
//  ALARM FUNCTIONS (ACTIVE-LOW RELAY)
// ═══════════════════════════════════════════════════════════════

void buzzerOn() {
    // NPN Transistor: HIGH turns transistor ON → Relay IN = GND → Active-Low Relay ON
    digitalWrite(BUZZER_PIN, HIGH);
    alarm_active = true;
    logBoth("🔊 Buzzer ON (Pin HIGH → Transistor ON → Relay ON)");
    sendToRPi("ALARM:ON");
}

void buzzerOff() {
    // NPN Transistor: LOW turns transistor OFF → Relay IN = 5V → Active-Low Relay OFF
    digitalWrite(BUZZER_PIN, LOW);
    alarm_active = false;
    logBoth("🔇 Buzzer OFF (Pin LOW → Transistor OFF → Relay OFF)");
    sendToRPi("ALARM:OFF");
}

void testAlarm() {
    logBoth("Testing alarm (3 beeps)...");
    for (int i = 0; i < 3; i++) {
        digitalWrite(BUZZER_PIN, HIGH);  // ON
        delay(500);
        digitalWrite(BUZZER_PIN, LOW);   // OFF
        delay(500);
    }
    // Ensure alarm is OFF after test
    digitalWrite(BUZZER_PIN, LOW);
    alarm_active = false;
    logBoth("✓ Alarm test complete - Relay OFF");
}

void hangUpCall() {
    Serial2.println("ATH");
    delay(1000);
    buzzerOff();
    is_ringing = false;
    call_handled = false;
    call_answered = false;
    current_caller = "";
    logBoth("📞 Call ended");
}

// ═══════════════════════════════════════════════════════════════
//  RASPBERRY PI COMMANDS
// ═══════════════════════════════════════════════════════════════

void handleRPiCommand(String cmd) {
    cmd.toLowerCase();
    cmd.trim();
    
    if (cmd == "test") {
        sendToRPi("TEST:OK");
    }
    else if (cmd == "status") {
        String status = "STATUS:OK,RING:" + String(is_ringing ? "YES" : "NO") + ",ALARM:" + String(alarm_active ? "ON" : "OFF");
        sendToRPi(status);
    }
    else if (cmd == "gps") {
        String loc = getGPSLocation();
        sendToRPi("GPS:" + loc);
    }
    else if (cmd == "alarm_on") {
        buzzerOn();
    }
    else if (cmd == "alarm_off") {
        buzzerOff();
    }
    else if (cmd == "call") {
        makeCall(phone_number);
        sendToRPi("CALL:INITIATED");
    }
    else if (cmd == "hangup") {
        hangUpCall();
        sendToRPi("CALL:ENDED");
    }
    else if (cmd.startsWith("sms:")) {
        int firstColon = cmd.indexOf(':');
        int secondColon = cmd.indexOf(':', firstColon + 1);
        if (secondColon > 0) {
            String number = cmd.substring(firstColon + 1, secondColon);
            String message = cmd.substring(secondColon + 1);
            sendSMS(number, message);
            sendToRPi("SMS:SENT");
        }
    }
}

// ═══════════════════════════════════════════════════════════════
//  GSM/GPS FUNCTIONS
// ═══════════════════════════════════════════════════════════════

void logBoth(String msg) {
    Serial.println(msg);
    SerialBT.println(msg);
}

void sendToRPi(String msg) {
    Serial1.println(msg);
}

bool getResponse(String cmd, String response, int timeout) {
    Serial2.println(cmd);
    unsigned long startTime = millis();
    String buffer = "";
    
    while (millis() - startTime < timeout) {
        if (Serial2.available()) {
            char c = Serial2.read();
            buffer += c;
            
            if (buffer.indexOf(response) >= 0) {
                return true;
            }
        }
    }
    return false;
}

void sendSMS(String number, String sms) {
    logBoth("📤 Sending SMS to: " + number);
    
    Serial2.println("AT+CMGF=1");
    delay(500);
    
    Serial2.print("AT+CMGS=\"");
    Serial2.print(number);
    Serial2.println("\"");
    delay(1000);
    
    Serial2.print(sms);
    delay(500);
    Serial2.write(26); // Ctrl+Z to send
    delay(3000);
    
    // Check for response
    String response = "";
    unsigned long timeout = millis() + 5000;
    while (millis() < timeout && Serial2.available()) {
        response += (char)Serial2.read();
    }
    
    if (response.indexOf("OK") >= 0 || response.indexOf("+CMGS:") >= 0) {
        logBoth("✓ SMS sent successfully to: " + number);
    } else if (response.indexOf("ERROR") >= 0) {
        logBoth("❌ SMS ERROR for: " + number);
        logBoth("   Response: " + response);
    } else {
        logBoth("⚠️ SMS status unknown for: " + number);
    }
}

bool connectGSM() {
    Serial2.println("AT+CREG?");
    delay(1000);
    
    String response = "";
    while (Serial2.available()) {
        response += (char)Serial2.read();
    }
    
    if (response.indexOf("+CREG: 0,1") >= 0 || response.indexOf("+CREG: 0,5") >= 0) {
        return true;
    }
    return false;
}

void initializeGSM() {
    Serial2.println("AT");
    delay(1000);
    Serial2.println("AT+CMGF=1");
    delay(500);
    Serial2.println("AT+CNMI=2,2,0,0,0");
    delay(500);
    Serial2.println("AT+CLIP=1");
    delay(500);
}

void initializeGPS() {
    Serial2.println("AT+QGPS=1");
    delay(1000);
    logBoth("📡 GPS started");
}

String getGPSLocation() {
    Serial2.println("AT+QGPSLOC=2");
    delay(3000);
    
    String response = "";
    while (Serial2.available()) {
        response += (char)Serial2.read();
    }
    
    if (response.indexOf("+QGPSLOC:") >= 0) {
        int start = response.indexOf(":") + 2;
        String data = response.substring(start);
        
        int comma1 = data.indexOf(',');
        int comma2 = data.indexOf(',', comma1 + 1);
        int comma3 = data.indexOf(',', comma2 + 1);
        
        if (comma1 > 0 && comma2 > 0 && comma3 > 0) {
            String lat = data.substring(comma1 + 1, comma2);
            String lon = data.substring(comma2 + 1, comma3);
            
            String location = "Lat: " + lat + ", Lon: " + lon;
            logBoth("📍 GPS: " + location);
            return location;
        }
    }
    
    logBoth("⚠️ GPS not fixed yet");
    return "GPS not fixed yet";
}

void makeCall(String number) {
    Serial2.print("ATD");
    Serial2.print(number);
    Serial2.println(";");
    delay(1000);
    logBoth("📞 Calling: " + number);
}

// ═══════════════════════════════════════════════════════════════
//  END OF CODE
// ═══════════════════════════════════════════════════════════════
