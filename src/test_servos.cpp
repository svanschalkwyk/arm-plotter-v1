#include <Arduino.h>
#include <Servo.h>

Servo mainServo;      // Pin 9 - Arm position
Servo secondServo;    // Pin 10 - Arm extension  
Servo penServo;       // Pin 11 - Pen lift/lower

// Calibrated values for main servo
const int MAIN_SERVO_ZERO = 12;     // Physical 0° (Y=0)
const int MAIN_SERVO_NINETY = 95;   // Physical 90° (X=0)

// Second servo physical range (absolute limits)
const int SECOND_ABS_MIN = -180;
const int SECOND_ABS_MAX = 180;

// Safe limits based on main servo angle
// At main = 0°, second cannot go below -30
// At main = 45°, second cannot go below -30
// For other main angles, calculate dynamically
const int SECOND_MIN_AT_MAIN_ZERO = -30;    // At m0, second min = -30
const int SECOND_MIN_AT_MAIN_MAX = -30;     // At m45, second min = -30
const int SECOND_MAX_AT_MAIN_ZERO = 180;    // At m0, second max (to be determined)
const int SECOND_MAX_AT_MAIN_MAX = 180;     // At m45, second max (to be determined)

// Pen servo calibration
const int PEN_UP_ANGLE = 0;
const int PEN_DOWN_ANGLE = 30;

// Movement settings
const int STEP_DELAY_MS = 20;
const int PEN_MOVE_DELAY = 200;
const int HOME_STEP_DELAY = 25;

// Function to get safe second servo min based on main angle
int getSecondMin(int mainAngle) {
  // Linear interpolation between limits at main=0 and main=45
  if (mainAngle <= 0) return SECOND_MIN_AT_MAIN_ZERO;
  if (mainAngle >= 45) return SECOND_MIN_AT_MAIN_MAX;
  
  // Interpolate for angles between 0 and 45
  float t = mainAngle / 45.0;
  return SECOND_MIN_AT_MAIN_ZERO + t * (SECOND_MIN_AT_MAIN_MAX - SECOND_MIN_AT_MAIN_ZERO);
}

// Function to get safe second servo max based on main angle
int getSecondMax(int mainAngle) {
  if (mainAngle <= 0) return SECOND_MAX_AT_MAIN_ZERO;
  if (mainAngle >= 45) return SECOND_MAX_AT_MAIN_MAX;
  
  float t = mainAngle / 45.0;
  return SECOND_MAX_AT_MAIN_ZERO + t * (SECOND_MAX_AT_MAIN_MAX - SECOND_MAX_AT_MAIN_ZERO);
}

// Validate and constrain second servo angle based on current main angle
int constrainSecondByMain(int mainAngle, int secondAngle) {
  int secondMin = getSecondMin(mainAngle);
  int secondMax = getSecondMax(mainAngle);
  
  if (secondAngle < secondMin) {
    Serial.print(F("⚠️ Second angle "));
    Serial.print(secondAngle);
    Serial.print(F("° limited to minimum "));
    Serial.print(secondMin);
    Serial.println(F("° for current main angle"));
    return secondMin;
  }
  
  if (secondAngle > secondMax) {
    Serial.print(F("⚠️ Second angle "));
    Serial.print(secondAngle);
    Serial.print(F("° limited to maximum "));
    Serial.print(secondMax);
    Serial.println(F("° for current main angle"));
    return secondMax;
  }
  
  return secondAngle;
}

int physicalToMainServo(int physicalAngle) {
  physicalAngle = constrain(physicalAngle, 0, 90);
  return MAIN_SERVO_ZERO + (physicalAngle * (MAIN_SERVO_NINETY - MAIN_SERVO_ZERO) / 90);
}

int physicalToSecondServo(int physicalAngle) {
  physicalAngle = constrain(physicalAngle, SECOND_ABS_MIN, SECOND_ABS_MAX);
  return map(physicalAngle, SECOND_ABS_MIN, SECOND_ABS_MAX, 0, 180);
}

void penUp() {
  penServo.write(PEN_UP_ANGLE);
  delay(PEN_MOVE_DELAY);
  Serial.println(F("Pen UP"));
}

void penDown() {
  penServo.write(PEN_DOWN_ANGLE);
  delay(PEN_MOVE_DELAY);
  Serial.println(F("Pen DOWN"));
}

// Move both servos together with safety limits
void moveBoth(int targetMain, int targetSecond) {
  // First, constrain targetMain
  targetMain = constrain(targetMain, 0, 45);  // Your workspace only goes to 45
  
  // Get current main angle
  int currentMainServo = mainServo.read();
  int currentMain = map(currentMainServo, MAIN_SERVO_ZERO, MAIN_SERVO_NINETY, 0, 90);
  
  // For movements, we need to dynamically adjust second limits during the move
  int currentSecondServo = secondServo.read();
  int currentSecond = map(currentSecondServo, 0, 180, SECOND_ABS_MIN, SECOND_ABS_MAX);
  
  int targetServoMain = physicalToMainServo(targetMain);
  int targetServoSecond = physicalToSecondServo(targetSecond);
  
  int steps = max(abs(targetServoMain - currentMainServo), 
                  abs(targetServoSecond - currentSecondServo));
  if (steps == 0) return;
  
  for (int step = 1; step <= steps; step++) {
    int newMainServo = currentMainServo + (targetServoMain - currentMainServo) * step / steps;
    int newMain = map(newMainServo, MAIN_SERVO_ZERO, MAIN_SERVO_NINETY, 0, 90);
    
    int newSecondServo = currentSecondServo + (targetServoSecond - currentSecondServo) * step / steps;
    int newSecond = map(newSecondServo, 0, 180, SECOND_ABS_MIN, SECOND_ABS_MAX);
    
    // Constrain second based on current main angle during movement
    int constrainedSecond = constrainSecondByMain(newMain, newSecond);
    int constrainedServoSecond = physicalToSecondServo(constrainedSecond);
    
    mainServo.write(newMainServo);
    secondServo.write(constrainedServoSecond);
    delay(STEP_DELAY_MS);
  }
}

// Move only second servo with safety limits
void safeMoveSecond(int targetSecond) {
  int currentMainServo = mainServo.read();
  int currentMain = map(currentMainServo, MAIN_SERVO_ZERO, MAIN_SERVO_NINETY, 0, 90);
  
  int constrainedTarget = constrainSecondByMain(currentMain, targetSecond);
  int targetServo = physicalToSecondServo(constrainedTarget);
  int currentServo = secondServo.read();
  
  if (targetServo > currentServo) {
    for (int a = currentServo; a <= targetServo; a++) {
      secondServo.write(a);
      delay(STEP_DELAY_MS);
    }
  } else {
    for (int a = currentServo; a >= targetServo; a--) {
      secondServo.write(a);
      delay(STEP_DELAY_MS);
    }
  }
}

// Draw a line with safety limits
void drawLine(int targetMain, int targetSecond) {
  // Constrain targetMain
  targetMain = constrain(targetMain, 0, 45);
  
  // Get current position
  int currentMainServo = mainServo.read();
  int currentMain = map(currentMainServo, MAIN_SERVO_ZERO, MAIN_SERVO_NINETY, 0, 90);
  
  // Constrain targetSecond based on targetMain (not current!)
  int constrainedSecond = constrainSecondByMain(targetMain, targetSecond);
  
  Serial.print(F("Drawing to: main="));
  Serial.print(targetMain);
  Serial.print(F("°, second="));
  Serial.print(constrainedSecond);
  Serial.println(F("°"));
  
  penDown();
  moveBoth(targetMain, constrainedSecond);
  penUp();
}

// Move without drawing
void moveTo(int targetMain, int targetSecond) {
  targetMain = constrain(targetMain, 0, 45);
  int constrainedSecond = constrainSecondByMain(targetMain, targetSecond);
  
  Serial.print(F("Moving to: main="));
  Serial.print(targetMain);
  Serial.print(F("°, second="));
  Serial.print(constrainedSecond);
  Serial.println(F("°"));
  
  penUp();
  moveBoth(targetMain, constrainedSecond);
}

void goHome() {
  Serial.println(F("\n=== Returning Home (Bottom Right) ==="));
  penUp();
  delay(500);
  
  // Move to safe home position (m0, s-30)
  moveBoth(0, -30);
  
  Serial.println(F("\n✓ Home position reached!\n"));
}

void drawSquare() {
  Serial.println(F("\n=== Drawing Safe Square ==="));
  
  // Move to start (Bottom Right)
  moveTo(0, -30);
  delay(500);
  
  // Draw square using safe limits
  drawLine(45, -30);   // Right edge (Top Right)
  drawLine(45, 180);   // Top edge to Bottom Left
  drawLine(0, 180);    // Left edge to Top Left
  drawLine(0, -30);    // Bottom edge back to start
  
  Serial.println(F("Square complete!\n"));
}

void showPosition() {
  int mainServoAngle = mainServo.read();
  int mainPhysical = map(mainServoAngle, MAIN_SERVO_ZERO, MAIN_SERVO_NINETY, 0, 90);
  
  int secondServoAngle = secondServo.read();
  int secondPhysical = map(secondServoAngle, 0, 180, SECOND_ABS_MIN, SECOND_ABS_MAX);
  
  int secondMin = getSecondMin(mainPhysical);
  int secondMax = getSecondMax(mainPhysical);
  
  Serial.println(F("\n=== Current Position ==="));
  Serial.print(F("Main: "));
  Serial.print(mainPhysical);
  Serial.println(F("°"));
  
  Serial.print(F("Second: "));
  Serial.print(secondPhysical);
  Serial.print(F("° (safe range: "));
  Serial.print(secondMin);
  Serial.print(F("° to "));
  Serial.print(secondMax);
  Serial.println(F("°)"));
  
  Serial.print(F("Pen: "));
  if (penServo.read() == PEN_UP_ANGLE) Serial.println(F("UP"));
  else Serial.println(F("DOWN"));
  
  Serial.println(F("=====================\n"));
}

void setup() {
  Serial.begin(9600);
  Serial.println(F("\n========================================="));
  Serial.println(F("Arm Plotter - With Safety Limits"));
  Serial.println(F("========================================="));
  Serial.println();
  Serial.println(F("SAFETY LIMITS:"));
  Serial.println(F("  At m0:    second min = -30°"));
  Serial.println(F("  At m45:   second min = -30°"));
  Serial.println(F("  Second max = 180° (adjust as needed)"));
  Serial.println(F("  Main max = 45° (workspace limit)"));
  Serial.println();
  Serial.println(F("Commands:"));
  Serial.println(F("  m[0-45]           - Move main servo only"));
  Serial.println(F("  s[-30-180]        - Move second servo (auto-limited)"));
  Serial.println(F("  home              - Go to Bottom Right (0°, -30°)"));
  Serial.println(F("  square            - Draw safe square"));
  Serial.println(F("  line M S          - Draw line with safety check"));
  Serial.println(F("  goto M S          - Move with safety check"));
  Serial.println(F("  up/down           - Pen control"));
  Serial.println(F("  status            - Show current position"));
  Serial.println();
  
  mainServo.attach(9);
  secondServo.attach(10);
  penServo.attach(11);
  
  // Initialize to home
  Serial.println(F("Initializing to home..."));
  mainServo.write(physicalToMainServo(0));
  secondServo.write(physicalToSecondServo(-30));
  penUp();
  delay(2000);
  
  Serial.println(F("\nReady! All movements now respect table limits.\n"));
}

void loop() {
  if (Serial.available()) {
    String cmd = Serial.readStringUntil('\n');
    cmd.trim();
    cmd.toLowerCase();
    
    if (cmd.startsWith("m")) {
      int angle = cmd.substring(1).toInt();
      if (angle >= 0 && angle <= 45) {
        Serial.println();
        moveBoth(angle, map(secondServo.read(), 0, 180, SECOND_ABS_MIN, SECOND_ABS_MAX));
        Serial.println(F("Complete!\n"));
      } else {
        Serial.println(F("Main angle limited to 0-45 for safety"));
      }
    }
    
    else if (cmd.startsWith("s")) {
      int angle = cmd.substring(1).toInt();
      safeMoveSecond(angle);
      Serial.println(F("Complete!\n"));
    }
    
    else if (cmd == "up") {
      penUp();
    }
    
    else if (cmd == "down") {
      penDown();
    }
    
    else if (cmd == "home") {
      goHome();
    }
    
    else if (cmd == "square") {
      drawSquare();
    }
    
    else if (cmd.startsWith("line")) {
      int mainAng, secondAng;
      if (sscanf(cmd.c_str(), "line %d %d", &mainAng, &secondAng) == 2) {
        if (mainAng >= 0 && mainAng <= 45) {
          drawLine(mainAng, secondAng);
        } else {
          Serial.println(F("Main angle must be 0-45"));
        }
      }
    }
    
    else if (cmd.startsWith("goto")) {
      int mainAng, secondAng;
      if (sscanf(cmd.c_str(), "goto %d %d", &mainAng, &secondAng) == 2) {
        if (mainAng >= 0 && mainAng <= 45) {
          moveTo(mainAng, secondAng);
        } else {
          Serial.println(F("Main angle must be 0-45"));
        }
      }
    }
    
    else if (cmd == "status") {
      showPosition();
    }
    
    else if (cmd.length() > 0) {
      Serial.println(F("Commands: m[0-45], s[-30-180], home, square, line M S, goto M S, up, down, status"));
    }
  }
  delay(50);
}