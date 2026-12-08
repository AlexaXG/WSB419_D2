//got array -> get binary -> get denary -> calculate checksum

#include <Arduino.h>

int sum=0;

//variables and constants
const int modules = 67;
const int my_time_array_length = 43;
float module_width = 0;

//arrays
//left and right digit binary values
const char* left_digits[10] = {"0001101", "0011001", "0010011", "0111101", "0100011", "0110001", "0101111", "0111011", "0110111", "0001011"};
const char* right_digits[10] = {"1110010", "1100110", "1101100", "1000010", "1011100", "1001110", "1010000", "1000100", "1001000", "1110100"};

//arrays to check against
//int denary_array[8] = {8,4,1,6,8,9,7,9};
//int binary_array[modules] = {1,0,1, 0,1,1,0,1,1,1, 0,1,0,0,0,1,1, 0,0,1,1,0,0,1, 0,1,0,1,1,1,1, 0,1,0,1,0, 1,0,0,1,0,0,0, 1,1,1,0,1,0,0, 1,0,0,0,1,0,0, 1,1,1,0,1,0,0, 1,0,1};
int my_time_array[my_time_array_length] = {1,1,1, 1,2,1,3, 1,1,3,2, 2,2,2,1, 1,1,1,4, 1,1,1,1,1, 1,2,1,3, 3,1,1,2, 1,3,1,2, 3,1,1,2, 1,1,1};

//my arrays
int my_binary_array[modules];
int my_denary_array[8];

//functions
int calculate_module_width();

void convert_to_binary();

void convert_time_into_binary();

bool check_guards();

void binary_to_denary();

int lookup_binary(const char* binary_string, const char* lookup[]);

void calculate_checksum();

void setup() {
  Serial.begin(9600);
}

void loop() {
  // put your main code here, to run repeatedly:
  calculate_module_width();
  convert_to_binary();
  if (check_guards()) {
    Serial.println("guard bars correct");
    delay(1000);
    binary_to_denary();
    calculate_checksum();

  }
  else {
    Serial.println("bad");
    delay(1000);
  }
}

bool check_guards() {

  // Start guard: 101
  if (my_binary_array[0] != 1 ||
      my_binary_array[1] != 0 ||
      my_binary_array[2] != 1) {

    Serial.println("Incorrect start guard.");
    return false;
  }

  // Centre guard: 01010
  if (my_binary_array[31] != 0 ||
     my_binary_array[32] != 1 ||
     my_binary_array[33] != 0 ||
     my_binary_array[34] != 1 ||
     my_binary_array[35] != 0) {

    Serial.println("Incorrect centre guard.");
    return false;
  }

  // End guard: 101
  if (my_binary_array[64] != 1 ||
     my_binary_array[65] != 0 ||
     my_binary_array[66] != 1) {

    Serial.println("Incorrect end guard.");
    return false;
  }

  Serial.println("All guard patterns are correct.");

  return true;
}

int calculate_module_width() {
  module_width = 0;
  //module width is the average of the first 3 values in my_time_array
  for (int i = 0; i < 3; i++) {
    module_width += my_time_array[i];
  }
  module_width = module_width / 3;
  return module_width;
}

void convert_to_binary() {
  //binary array index variable
  int binary_array_index=0;
  //time array index variable is j
  for (int j; j<my_time_array_length; j++) {
    //number of bits in a row from one bar width
    int no_bits = my_time_array[j]/module_width;
    if (j%2==0) {
      while (no_bits>0) {
        my_binary_array[binary_array_index] = 1;
        binary_array_index++;
        no_bits --;
      }
    }
    else if (j%2==1) {
      while (no_bits>0) {
        my_binary_array[binary_array_index] = 0;
        binary_array_index++;
        no_bits --;
      }
    }
  }
  Serial.print("binary array = {");
  for (int k = 0; k<modules; k++) {
    Serial.print(my_binary_array[k]);
    Serial.print(", ");
    delay(100);
  }
  Serial.println("}");
  delay(100);
}

void binary_to_denary() {
  //temporarily store binary sequence of one digit
  //length is 8 because \0 is for end of string
  char binary_string[8];
  for (int digit = 0; digit<4; digit++) {
      //first digit starts at 4th bit (index 3)
    int start_index = 3 + (digit*7);
    //add the 7 bits to a string for comparison
    for (int i = 0; i<7; i++) {
      binary_string[i] = '0' + my_binary_array[i+start_index];
    }
    //
    binary_string[7] = '\0';
    my_denary_array[digit] = lookup_binary(binary_string, left_digits);
  }
  for (int digit = 0; digit<4; digit++) {
      //first digit starts at 4th bit (index 3)
    int start_index = 36 + (digit*7);
    //add the 7 bits to a string for comparison
    for (int i = 0; i<7; i++) {
      binary_string[i] = '0' + my_binary_array[i+start_index];
    }
    //
    binary_string[7] = '\0';
    my_denary_array[digit+4] = lookup_binary(binary_string, right_digits);
  }
  for (int k=0; k<8; k++) {
    Serial.print("array value ");
    Serial.print(k+1);
    Serial.print(" is ");
    Serial.println(my_denary_array[k]);
    delay(1000);
  }
}

int lookup_binary(const char* binary_string, const char* lookup[]) {
  for (int j = 0; j < 10; j++) {
    if (strcmp(binary_string, lookup[j]) == 0) {
      return j;
    }
  }
  return -1;
}

void calculate_checksum(){
  int sum = 0;
  int calculated_checkdigit = 0;
  int checkdigit = my_denary_array[7];
  Serial.println("calculating checksum:");
  delay(1000);
  //sum the number with correct weightings
  for (int i=0; i<7; i++){
    //odd number indexes (2nd 4th etc numbers) have a weighting of 1
    if (i%2==1){
      if (i==0){
        Serial.print("0");
        Serial.print("+");
        Serial.print(my_denary_array[i]);
        Serial.print("=");
        sum += my_denary_array[i];
        Serial.println(sum);    
        }
      else {
        Serial.print(sum);
        Serial.print("+");
        Serial.print(my_denary_array[i]);
        Serial.print("=");
        sum += my_denary_array[i];
        Serial.println(sum);
      }
    }
    //even number indexes (1st, 3rd etc numbers) have a weighting of 3
    else {
      Serial.print(sum);
      sum += my_denary_array[i]*3;
      Serial.print("+");
      Serial.print(my_denary_array[i]);
      Serial.print("*3=");
      Serial.println(sum);
    }
    delay(1000);
  }

  if (sum%10==0){
    calculated_checkdigit = 0;
  }
  else {
  calculated_checkdigit = 10-(sum%10);
  }
  Serial.print("array at 8 is ");
  Serial.println(checkdigit);
  delay(1000);
  Serial.print("calculated checkdigit is: ");
  Serial.println(calculated_checkdigit);
  delay(1000);
  if (calculated_checkdigit==checkdigit){
    Serial.println("calculated checkdigit correctly");
  }
  else {
    Serial.println("calculated checkdigit incorrectly");
  }
  delay(1000);
}