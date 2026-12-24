//JUST barcode reading NOT decoding yet
#include <Arduino.h>

//variables
const int sensor_pin = A2;

//sensor threshold between black (<threshold) and white (>threshold)
//TEST SENSOR IS DIGITAL SO NOT NEEDED
int threshold = 500;

//variable for storing time periods in duration array
int bar_count = 0;

//initially colour is white
bool current_colour = false;
bool previous_colour = false;

//detect quiet zone
bool quiet_zone = true;
//bool for barcode part of code
bool barcode_reading = true;

//time variables
const int modules = 5;
unsigned long previous_time = 0;
unsigned long last_change_time = 0;
unsigned long duration[modules] = {0,0,0,0,0};

//define functions

bool get_colour();

void read_barcode();

int calculate_module_width();

void setup() {
  Serial.begin(9600);

  pinMode(sensor_pin, INPUT);

  previous_colour = get_colour();
}

void loop() {
  if (barcode_reading) {
    read_barcode();
  }
  else {
    //if no colour change for 4 seconds then barcode reading is finished
    //and current colour is white
    long int end_quiet_zone = millis();
    //time change
    if (current_colour == false and (end_quiet_zone-last_change_time) >= 4000) {
      quiet_zone = true;
      Serial.println("End of barcode! :)");
      delay(1000);

      for (int i=0; i<modules; i++) {
        Serial.print("Duration ");
        Serial.print(i+1);
        Serial.print(": ");
        Serial.println(duration[i]);
        delay(1000);
      }
    }
    float w = calculate_module_width();
    Serial.print("Module width: ");
    Serial.println(w);
    delay(1000);
  }
}

bool get_colour() {
  int value = analogRead(sensor_pin);

  //determine current bar colour based off sensor reading
  //CHANGE TO DIGITAL READ FOR TEST SENSOR
  if (value<threshold){

    return true; //black
  }
  else {
    return false; //white
  }
}

void read_barcode(){
  current_colour = get_colour();
  //detect colour transition
  if (current_colour != previous_colour){

    //time of transition
    last_change_time = millis();

    //if quiet zone
    if (quiet_zone){
      
      //start of guard bar = colour changes from white to black
      if (previous_colour == false && current_colour == true) {

        //record time at beginning of guard bar
        previous_time = last_change_time;

        //end of quiet zone
        quiet_zone = false;

        Serial.println("Start of barcode detected!");

      }
      //end of guard bar code:
    }
    else {
      //calculate time period and store in array
      unsigned long time_period = last_change_time - previous_time;
      Serial.print(last_change_time);
      Serial.print("-");
      Serial.print(previous_time);
      Serial.print("=");
      Serial.println(time_period);
      delay(100);
      //store if array is not full
      if (bar_count < modules) {
        duration[bar_count] = time_period;
        bar_count++;
      }
      else {
        Serial.println("Array full!");
        delay(1000);
        barcode_reading = false;
      }   
      //update previous time for next detection
      previous_time = last_change_time;
    }
  }
  //update previous colour for next detection
  previous_colour = current_colour;
}

int calculate_module_width() {
  float module_width = 0;
  //module width is the average of the first 3 values in my_time_array
  for (int i = 0; i < 3; i++) {
    module_width += duration[i];
    Serial.print("Module sum: ");
    Serial.println(module_width);
    delay(200);
  }
  module_width = module_width / 3;
  return module_width;
}
