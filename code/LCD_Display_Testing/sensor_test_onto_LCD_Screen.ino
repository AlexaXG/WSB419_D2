#include <LiquidCrystal.h>

LiquidCrystal lcd(12, 11, 5, 4, 3, 2);

int IR_Pins[5] = {A4, A3, A2, A1, A0};
int IR_Val[5];
int IR_Bit[5];
int threshold = 500;

void setup() {
  Serial.begin(9600);
  lcd.begin(16, 2);
  lcd.print("A0-A4:");
}

void loop() {
  for (int i = 0; i < 5; i++) {
    IR_Val[i] = analogRead(IR_Pins[i]);
    if (IR_Val[i] > threshold) {
      IR_Bit[i] = 1;
    } else {
      IR_Bit[i] = 0;
    }
  }
  lcd.setCursor(0, 1);
  lcd.print(IR_Bit[0]);
  lcd.print(" ");
  lcd.print(IR_Bit[1]);
  lcd.print(" ");
  lcd.print(IR_Bit[2]);
  lcd.print(" ");
  lcd.print(IR_Bit[3]);
  lcd.print(" ");
  lcd.print(IR_Bit[4]);
  lcd.print(" ");
  
  Serial.println();
  delay(0);
}
/*

HERE IS THE PINOUT FOR THE ARDUINO, CHANGE TO WHAT YOU FEEL MORE COMPFORTABLE IF NEEDED.

right_2 = A4
right_1 = A3
Centre =  A2
Left_1  =  A1
Left_2  = A0

Use the digital sensor to test the weighted theory witht he PD control
if that works we can start moving onto how to intergrate the values from digital to ANALOGUE


*/
