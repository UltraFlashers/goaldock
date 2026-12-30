/*
  Test au multimètre : les broches IO0 (GPIO0) et TXD (GPIO43) passent de 0 V à 3,3 V toutes les 4 secondes.
  Mesurer en tension continue entre GND et le bout du fil de données, côté ruban, ruban débranché de ce fil.
    0 V puis 3,3 V, en alternance : la broche et le fil sont bons
    toujours la même valeur : mauvaise broche, ou fil / soudure coupé
  Quand IO0 est à 3,3 V, TXD est à 0 V, et inversement. L'écran reste noir pendant ce test, c'est normal.
*/
void setup() {
  Serial.begin(115200);
  pinMode(0, OUTPUT);
  pinMode(43, OUTPUT);
}

void loop() {
  static bool haut = false;
  haut = !haut;
  digitalWrite(0, haut);
  digitalWrite(43, !haut);
  Serial.println(haut ? "IO0 : 3,3 V   TXD : 0 V" : "IO0 : 0 V   TXD : 3,3 V");
  delay(4000);
}
