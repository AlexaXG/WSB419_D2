//JUST barcode reading NOT decoding yet
#include <Arduino.h>

//variables
const int sensor_pin = A2;

//sensor threshold between black (<threshold) and white (>threshold)
//TEST SENSOR IS DIGITAL SO NOT NEEDED
//int threshold = 500;

//variable for storing time periods in period array
int bar_count = 0;

//initially colour is white == 0 binary
bool current_colour = 0;
bool previous_colour = 0;

//detect quiet zone
bool quiet_zone = true;

//total bits
const int modules = 67;
//array full
bool full = false;

//time variables
unsigned long previous_time = 0;
unsigned long current_time = 0;
unsigned long period_array[modules];

unsigned long bot_time = 0;


//define functions

bool get_colour();

void barcode_time_array();

bool quiet_zone_detected();

void setup() {
  Serial.begin(9600);

  pinMode(sensor_pin, INPUT);

  //previous_colour = get_colour();
}

void loop() {
  // put your main code here, to run repeatedly:
  //read_barcode();
  barcode_time_array();
}

bool get_colour(){
  int value = digitalRead(sensor_pin);

  //CHANGE TO DIGITAL READ FOR TEST SENSOR
  //if (value<threshold){

  //determine current bar colour based off sensor reading
  //sensor reading 1 is white but boolean white is 0 so invert values
  if (value==0){
    return 1; //black
  }
  else {
    return 0; //white
  }
}

void barcode_time_array(){
  if (!full) {
    //start current colour changes to 1 (black)
    current_colour = get_colour();

    //detect colour transition
    if (current_colour != previous_colour){
      Serial.println("colour changed");
      delay(1000);

      //time of transition
      current_time = millis();

      //if quiet zone
      if (quiet_zone){
      
        //start of guard bar = colour changes from white to black
        if (previous_colour == false && current_colour == true){

          //record time at beginning of guard bar
          previous_time = current_time;

          //end of quiet zone
          quiet_zone = false;

          Serial.println("Start of barcode detected!");

        }
        //end of guard bar code:
      }
      else {
        //calculate time period and store in array
        unsigned long time_period = current_time - previous_time;
        //Serial.print("Time period:  ");
        //Serial.println(time_period);

        //store if array is not full
        if (bar_count < modules){
          period_array[bar_count] = time_period;
          bar_count++;
        }
        else {
          Serial.println("Array full!");
          full = true;
        }   
        //update previous time for next detection
        previous_time = current_time;
      }
    }
    //update previous colour for next detection
    previous_colour = current_colour;

    if (previous_colour==0 && current_colour==0) {
      quiet_zone = true;
    }
  }
  else {
    for (int i; i<modules; i++) {
      Serial.print("Duration ");
      Serial.print(i);
      Serial.print(" : ");
      Serial.println(period_array[i]);
    }
  }
}

bool quiet_zone_detected(){
  int quiet_zone_count = 0;
  //colour stays white
  while (quiet_zone_count<8){
    if (current_colour == false && previous_colour == false){
      
      quiet_zone_count++;
    } 
  }
}