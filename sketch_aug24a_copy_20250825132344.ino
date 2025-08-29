#include <ESP8266WiFi.h>
#include <Ultrasonic.h>
#include <WiFiManager.h> 
#include <ESP8266WebServer.h>
#include <Firebase_ESP_Client.h>
#include <SoftwareSerial.h>
#include <TinyGPS++.h>
#include "addons/TokenHelper.h"
#include "addons/RTDBHelper.h"

#define TRIG_PIN 5 // Ultrasonic Sensor Trigger D1
#define ECHO_PIN 4  // Ultrasonic Sensor Echo D2
#define MAGNETIC_SWITCH 14 //D5
#define BIN_LOCK 12 //D6
#define RX_PIN 13 //GPS module rxd pin D7
#define TX_PIN 15 //GPS module txd pin D8

#define GPSBaud 9600

#define API_KEY "AIzaSyDHUWTpcFr3Wn5m92hm1B3-P3P1Grtw9Zs"
#define DATABASE_URL "https://go-green-1455b-default-rtdb.firebaseio.com"

String binId = "bin1";
int wasteLevel = 0;
int wastePercentage = 0;
float binHeight = 0;
bool isOpen = false;
int currentLockStatus = 0;
float lat = 0;
float lng = 0;
float prevLevel = 0;
float newLevel = 0;
float delta = 0;

Ultrasonic ultrasonic(TRIG_PIN, ECHO_PIN);

FirebaseData fbdo;
FirebaseAuth auth;
FirebaseConfig config;
unsigned long sendDataPrevMillis = 0;
unsigned long getDataPrevMillis = 0;
unsigned long getDisposePrevMillis = 0;
bool signupOK = false;
bool lidJustOpened = false;


TinyGPSPlus gps;
SoftwareSerial ss(RX_PIN,TX_PIN);

void setup() {
  pinMode(TRIG_PIN, OUTPUT);  // Set TRIG_PIN as output
  pinMode(ECHO_PIN, INPUT);   // Set ECHO_PIN as input
  pinMode(BIN_LOCK, OUTPUT);
  pinMode( MAGNETIC_SWITCH,INPUT_PULLUP);
  Serial.begin(9600);
  WiFiManager wifiManager;
  wifiManager.autoConnect("SmartBinAP"); // SSID for setup portal
  Serial.println("Connected to WiFi!");
  binHeight = ultrasonic.read();
  ss.begin(GPSBaud);
  Serial.println("GPS module initializing...");

  // firebase config
  config.api_key = API_KEY;
  config.database_url = DATABASE_URL;
  if(Firebase.signUp(&config,&auth,"","")){
    Serial.print("SignUp OK");
    signupOK =true;
  } else {
    Serial.printf("%s\n",config.signer.signupError.message.c_str());
  }
  config.token_status_callback = tokenStatusCallback;
  Firebase.begin(&config, &auth);
  Firebase.reconnectWiFi(true);
  digitalWrite(BIN_LOCK,LOW);
  
}

void loop() {
  Serial.print("Sats: ");
  Serial.println(gps.satellites.value());
  while(ss.available()>0){
    gps.encode(ss.read());
    if(gps.location.isUpdated()){
      lat = gps.location.lat();
      lng = gps.location.lng();
      Serial.println(gps.location.lat(), 6);
      Serial.println(gps.location.lng(), 6);
      setBinLocation();
    }
  }
  Serial.print("Bin Height is: ");
  Serial.print(binHeight);
  wasteLevel = getWasteLevel();
  wastePercentage = ((1 - (wasteLevel/binHeight))*100);
  Serial.print("\t Distance is: ");
  Serial.print(wasteLevel);
  Serial.print("\t Filled Percentage is: ");
  Serial.print(wastePercentage);
  Serial.println("%");
  getBinLockStatus();
  if(isOpen && !lidJustOpened){
    Serial.println("Lock Status opened");
    prevLevel = getWasteLevel();
    Serial.print("Prev Level");
    Serial.println(prevLevel);
    lidJustOpened = true;
    digitalWrite(BIN_LOCK,HIGH);
  }
  if(isOpen && digitalRead(MAGNETIC_SWITCH) == 1){
    currentLockStatus = 1;
  }
  if(lidJustOpened && isOpen && digitalRead(MAGNETIC_SWITCH) == 0 && digitalRead(MAGNETIC_SWITCH) != currentLockStatus){
    if(Firebase.ready() && (millis() - sendDataPrevMillis > 1000 || sendDataPrevMillis == 0)){
    sendDataPrevMillis = millis();
    if(Firebase.RTDB.setBool(&fbdo,"/bins/"+binId+"/isOpen",false)){
      Serial.println("Successfully Locked The Bin!");
      digitalWrite(BIN_LOCK,LOW);
      newLevel = getWasteLevel();  
      Serial.print("New Level");
      Serial.println(newLevel);
      lidJustOpened = false;
      currentLockStatus = 0;
      delay(2000);
      firebaseUpdate();
      disposeChange();
    } else {
      Serial.println("Failed :" + fbdo.errorReason());
    }
  } else {
    Serial.println("Bin didn't open by the User or lid is still open.....");
  }
  }

  delay(1000);
}

int getWasteLevel() {
  float distance = ultrasonic.read();
  if(distance>binHeight && distance >0) {
    distance = binHeight;
  }
    return distance;
}

void firebaseUpdate(){
  if(Firebase.ready() && (millis() - sendDataPrevMillis > 1000 || sendDataPrevMillis == 0)){
    sendDataPrevMillis = millis();
    if(Firebase.RTDB.setFloat(&fbdo,"/bins/"+binId+"/level",wastePercentage)){
      Serial.println("Successfully Updated!");
    } else {
      Serial.println("Failed :" + fbdo.errorReason());
    }
  } else {
    Serial.println("Error Bin Updating.....");
  }
  
}

void getBinLockStatus(){
  if(Firebase.ready() && (millis() - getDataPrevMillis > 1000 || getDataPrevMillis == 0)){
    getDataPrevMillis = millis();
    if(Firebase.RTDB.getBool(&fbdo,"/bins/"+binId+"/isOpen")){
      isOpen = fbdo.boolData();
      Serial.print("Bin is :");
      Serial.println(isOpen);
    } else {
      Serial.println("Error.....");
    }
  }
}

void setBinLocation(){
  if(Firebase.ready() && (millis() - sendDataPrevMillis > 1000 || sendDataPrevMillis == 0)){
    sendDataPrevMillis = millis();
    if(Firebase.RTDB.setFloat(&fbdo,"/bins/"+binId+"/lat",lat)){
      Serial.println("Successfully Updated the Latitude!");
    } else {
      Serial.println("Failed :" + fbdo.errorReason());
    }
    if(Firebase.RTDB.setFloat(&fbdo,"/bins/"+binId+"/lng",lng)){
      Serial.println("Successfully Updated the Longitude!");
    } else {
      Serial.println("Failed :" + fbdo.errorReason());
    }
  } else {
    Serial.println("Error Bin Location Updating.....");
  }
}

void disposeChange(){
  if(Firebase.ready() && (millis() - getDisposePrevMillis > 1000 || getDisposePrevMillis == 0)){
    getDisposePrevMillis = millis();
    if(prevLevel > newLevel){
      delta = prevLevel - newLevel;
    } else {
      delta = 0;
    }
    Serial.print("Delta is: ");
    Serial.println(delta);
    if(Firebase.RTDB.getString(&fbdo,"/bins/"+binId+"/currentDisposalId")){
      String disposalId = fbdo.stringData();
      Serial.print("disposalId is: ");
      Serial.println(disposalId);
    if (Firebase.RTDB.getString(&fbdo, "/bins/" + binId + "/currentUserKey")){
      String userId = fbdo.stringData();
      Serial.print("userId is: ");
      Serial.println(userId);
      if(disposalId && userId){
        Serial.print("uploading Delta is: ");
        Serial.println(delta);
        Firebase.RTDB.setFloat(&fbdo,"/disposals/"+userId+"/"+disposalId+"/heightChange",delta);
        Firebase.RTDB.setString(&fbdo,"/disposals/"+userId+"/"+disposalId+"/status","completed");
        if(Firebase.RTDB.deleteNode(&fbdo,"/bins/"+binId+"/currentDisposalId") && Firebase.RTDB.deleteNode(&fbdo,"/bins/"+binId+"/currentUserKey")){
          Serial.println("successfully removed disposal id and user key");
        }else {
          Serial.print("Firebase set failed: ");
          Serial.println(fbdo.errorReason());
        }
      }
    } else {
      Serial.println("Failed :" + fbdo.errorReason());
    }
    } else {
      Serial.println("Failed :" + fbdo.errorReason());
    }
  } else {
    Serial.println("Error Bin change Updating.....");
  }
}