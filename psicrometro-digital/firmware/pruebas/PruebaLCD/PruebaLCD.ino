#include <LiquidCrystal.h>

LiquidCrystal lcd(19, 23, 13, 26, 14, 27); // RS, E, D4, D5, D6, D7

void setup() {
  lcd.begin(20, 4); // 20 columnas, 4 filas
  lcd.print("Hola mundo");
}

void loop(){
  
}