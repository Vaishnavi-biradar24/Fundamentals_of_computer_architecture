// =========================================================
// CATCH THE ROCKET
// LEVEL 0 + 1 + 2 + 3 + 4 + 5
// =========================================================

#define TRACKER_GLITCHES 1

#define TOTAL_READINGS 100000UL
#define CYCLE_BUDGET 12000UL
#define GLITCH_LIMIT 20.0f

#include "official_tracker.h"


// =========================================================
// ROCKET STATE
// =========================================================

struct RocketState {

  // LEVEL 5
  uint32_t readingsReceived;
  uint32_t validReadings;
  uint32_t worstCycles;
  uint32_t worstReadingIndex;

  // LEVEL 1
  double sumT;
  double sumH;
  double sumTH;
  double sumT2;

  // LEVEL 2
  double sumT3;
  double sumT4;
  double sumT2H;

  uint32_t descentCount;
  uint32_t coastCount;

  double coastSumT;
  double coastSumH;
  double coastSumTH;
  double coastSumT2;

  double coastA;
  double coastB;
  double coastC;

  double descentB;
  double descentA;

  // LEVEL 3
  bool deployDetected;
  uint32_t deployDetectIndex;

  double deployTime;
  double deployAltitude;

  // LEVEL 3 COAST REGRESSION
  uint32_t level3CoastCount;

  float level3SumT;
  float level3SumH;
  float level3SumTH;
  float level3SumT2;
  float level3SumT3;
  float level3SumT4;
  float level3SumT2H;

  double level3CoastA;
  double level3CoastB;
  double level3CoastC;

  double level3Center;

  // EARLY COAST MODEL
  float earlyH0;
  float earlyH4;
  float earlyH8;

  float earlyB;
  float earlyC;

  // RECENT HISTORY
  float history[512];

  // ROLLING SLOPE DETECTOR
  float windowSumH;
  float windowSumAgeH;

  uint32_t windowCount;
  uint32_t deployStreak;

  // LEVEL 4
  uint32_t glitchCount;
  float previousGoodH;
};


RocketState state = {};


// =========================================================
// LEVEL 3: ADD COAST READING
// =========================================================

inline void addLevel3Coast(float t, float h) {

  float t2 = t * t;

  state.level3CoastCount++;

  state.level3SumT += t;
  state.level3SumH += h;
  state.level3SumTH += t * h;
  state.level3SumT2 += t2;
  state.level3SumT3 += t2 * t;
  state.level3SumT4 += t2 * t2;
  state.level3SumT2H += t2 * h;
}


// =========================================================
// LEVEL 3: REMOVE COAST READING
// =========================================================

inline void removeLevel3Coast(float t, float h) {

  float t2 = t * t;

  state.level3CoastCount--;

  state.level3SumT -= t;
  state.level3SumH -= h;
  state.level3SumTH -= t * h;
  state.level3SumT2 -= t2;
  state.level3SumT3 -= t2 * t;
  state.level3SumT4 -= t2 * t2;
  state.level3SumT2H -= t2 * h;
}


// =========================================================
// LEVEL 3: SOLVE COAST QUADRATIC
// =========================================================

void solveLevel3Coast(double center) {

  double N = (double)state.level3CoastCount;

  double S1 =
    (double)state.level3SumT
    - center * N;

  double S2 =
    (double)state.level3SumT2
    - 2.0 * center * (double)state.level3SumT
    + center * center * N;

  double S3 =
    (double)state.level3SumT3
    - 3.0 * center * (double)state.level3SumT2
    + 3.0 * center * center * (double)state.level3SumT
    - center * center * center * N;

  double S4 =
    (double)state.level3SumT4
    - 4.0 * center * (double)state.level3SumT3
    + 6.0 * center * center * (double)state.level3SumT2
    - 4.0 * center * center * center * (double)state.level3SumT
    + center * center * center * center * N;

  double XH1 =
    (double)state.level3SumTH
    - center * (double)state.level3SumH;

  double XH2 =
    (double)state.level3SumT2H
    - 2.0 * center * (double)state.level3SumTH
    + center * center * (double)state.level3SumH;

  double H = (double)state.level3SumH;

  double D =
    N * (S2 * S4 - S3 * S3)
    - S1 * (S1 * S4 - S2 * S3)
    + S2 * (S1 * S3 - S2 * S2);

  double Da =
    H * (S2 * S4 - S3 * S3)
    - S1 * (XH1 * S4 - S3 * XH2)
    + S2 * (XH1 * S3 - S2 * XH2);

  double Db =
    N * (XH1 * S4 - S3 * XH2)
    - H * (S1 * S4 - S2 * S3)
    + S2 * (S1 * XH2 - XH1 * S2);

  double Dc =
    N * (S2 * XH2 - XH1 * S3)
    - S1 * (S1 * XH2 - XH1 * S2)
    + H * (S1 * S3 - S2 * S2);

  state.level3CoastA = Da / D;
  state.level3CoastB = Db / D;
  state.level3CoastC = Dc / D;
  state.level3Center = center;
}


// =========================================================
// LEVEL 3: HEIGHT FROM COAST PARABOLA
// =========================================================

double level3CoastHeight(double t) {

  double x = t - state.level3Center;

  return
    state.level3CoastA
    + state.level3CoastB * x
    + state.level3CoastC * x * x;
}


// =========================================================
// LEVEL 3: FIND DEPLOYMENT
// =========================================================

bool findDeployment() {

  double C = state.level3CoastC;
  double center = state.level3Center;

  double quadraticB =
    state.level3CoastB
    - state.descentB
    - 2.0 * C * center;

  double quadraticA =
    state.level3CoastA
    - state.level3CoastB * center
    + C * center * center
    - state.descentA;

  double discriminant =
    quadraticB * quadraticB
    - 4.0 * C * quadraticA;

  if (discriminant < 0.0) {
    return false;
  }

  double root = sqrt(discriminant);

  double denominator = 2.0 * C;

  double t1 =
    (-quadraticB + root)
    / denominator;

  double t2 =
    (-quadraticB - root)
    / denominator;

  double apogeeTime =
    center
    - state.level3CoastB / (2.0 * C);

  double chosenTime = -1.0;

  if (t1 > apogeeTime && t1 < 45.0) {
    chosenTime = t1;
  }

  if (t2 > apogeeTime && t2 < 45.0) {

    if (chosenTime < 0.0 || t2 > chosenTime) {
      chosenTime = t2;
    }
  }

  if (chosenTime < 0.0) {
    return false;
  }

  state.deployTime = chosenTime;

  state.deployAltitude =
    level3CoastHeight(chosenTime);

  return true;
}


// =========================================================
// SETUP
// =========================================================

void setup() {

  Serial.begin(115200);

  float previousGoodH = 0.0f;
  uint32_t glitchCount = 0;


  // =======================================================
  // RECEIVE EXACTLY 100,000 READINGS
  // =======================================================

  for (uint32_t i = 0;
       i < TOTAL_READINGS;
       i++) {


    // =====================================================
    // GET EXACTLY ONE TRACKER READING
    // =====================================================

    float h =
      nextAltitude();


    // =====================================================
    // LEVEL 5:
    // START CYCLE MEASUREMENT AFTER nextAltitude()
    // =====================================================

    uint32_t start =
      ESP.getCycleCount();


    // =====================================================
    // LEVEL 4: GLITCH DETECTION
    // =====================================================

    if (i < 1000) {

      previousGoodH = h;
    }

    else {

      if (h > previousGoodH + GLITCH_LIMIT ||
          h < previousGoodH - GLITCH_LIMIT) {

        glitchCount++;

        h = previousGoodH;
      }

      else {

        previousGoodH = h;
      }
    }


    // =====================================================
    // TIME
    // =====================================================

    double t =
      i / 1000.0;


    // =====================================================
    // LEVEL 3: RECENT HISTORY
    // =====================================================

    if (!state.deployDetected) {

      state.history[
        i % 512
      ] = h;
    }


    // =====================================================
    // SAVE THREE EARLY COAST POINTS
    // =====================================================

    if (i == 0) {

      state.earlyH0 =
        h;
    }


    if (i == 4000) {

      state.earlyH4 =
        h;
    }


    if (i == 7999) {

      state.earlyH8 =
        h;

      float c =
        (
          state.earlyH8
          - 2.0f * state.earlyH4
          + state.earlyH0
        )
        / 32.0f;

      float b =
        (
          state.earlyH4
          - state.earlyH0
        )
        / 4.0f
        - 4.0f * c;

      state.earlyB = b;
      state.earlyC = c;
    }


    // =====================================================
    // LEVEL 1: DESCENT
    // =====================================================

    if (t >= 45.0) {

      state.sumT += t;
      state.sumH += h;
      state.sumTH += t * h;
      state.sumT2 += t * t;

      state.descentCount++;
    }


    // =====================================================
    // LEVEL 2: COAST
    // =====================================================

    if (t < 8.0) {

      state.coastCount++;

      state.coastSumT += t;
      state.coastSumH += h;
      state.coastSumTH += t * h;
      state.coastSumT2 += t * t;

      state.sumT3 += t * t * t;
      state.sumT4 += t * t * t * t;
      state.sumT2H += t * t * h;
    }


    // =====================================================
    // LEVEL 3 INITIALIZATION
    // =====================================================

    if (i == 7999) {

      state.level3CoastCount =
        state.coastCount;

      state.level3SumT =
        (float)state.coastSumT;

      state.level3SumH =
        (float)state.coastSumH;

      state.level3SumTH =
        (float)state.coastSumTH;

      state.level3SumT2 =
        (float)state.coastSumT2;

      state.level3SumT3 =
        (float)state.sumT3;

      state.level3SumT4 =
        (float)state.sumT4;

      state.level3SumT2H =
        (float)state.sumT2H;
    }


    // =====================================================
    // LEVEL 3 COAST DATA
    // =====================================================

    if (i >= 8000 &&
        !state.deployDetected) {

      addLevel3Coast(
        (float)t,
        h
      );
    }


    // =====================================================
    // LEVEL 3 ROLLING DEPLOYMENT DETECTOR
    // =====================================================

    if (!state.deployDetected) {

      if (state.windowCount < 256) {

        state.windowSumAgeH +=
          state.windowSumH;

        state.windowSumH +=
          h;

        state.windowCount++;
      }

      else {

        uint32_t oldIndex =
          i - 256;

        float oldH =
          state.history[
            oldIndex % 512
          ];

        state.windowSumAgeH +=
          state.windowSumH
          - 256.0f * oldH;

        state.windowSumH -=
          oldH;

        state.windowSumH +=
          h;
      }


      if (i >= 8255 &&
          (i & 3U) == 0U) {

        const float meanAge =
          127.5f;

        const float slopeScale =
          0.0007152663f;

        float observedSlope =
          -(
            state.windowSumAgeH
            - meanAge * state.windowSumH
          )
          * slopeScale;

        float predictedSlope =
          state.earlyB
          + 2.0f
          * state.earlyC
          * (float)t;

        if (observedSlope >
            predictedSlope + 5.0f) {

          state.deployStreak++;
        }

        else {

          state.deployStreak = 0;
        }

        if (state.deployStreak >= 5) {

          state.deployDetected =
            true;

          state.deployDetectIndex =
            i;
        }
      }
    }


    // =====================================================
    // LEVEL 5:
    // END CYCLE MEASUREMENT
    // =====================================================

    uint32_t end =
      ESP.getCycleCount();


    // =====================================================
    // LEVEL 5:
    // 32-BIT CYCLE DIFFERENCE
    // =====================================================

    uint32_t cycles =
      end - start;


    // =====================================================
    // LEVEL 5:
    // SAVE SLOWEST READING
    // =====================================================

    if (cycles >
        state.worstCycles) {

      state.worstCycles =
        cycles;

      state.worstReadingIndex =
        i;
    }


    // =====================================================
    // TOTAL READINGS
    // =====================================================

    state.readingsReceived++;
  }


  // =======================================================
  // LEVEL 5:
  // VALID READING COUNT
  // =======================================================

  state.validReadings =
    state.readingsReceived
    - glitchCount;

  state.previousGoodH =
    previousGoodH;

  state.glitchCount =
    glitchCount;


  // =======================================================
  // LEVEL 1: LINEAR REGRESSION
  // =======================================================

  state.descentB =
    (
      state.descentCount
      * state.sumTH
      -
      state.sumT
      * state.sumH
    )
    /
    (
      state.descentCount
      * state.sumT2
      -
      state.sumT
      * state.sumT
    );

  state.descentA =
    (
      state.sumH
      -
      state.descentB
      * state.sumT
    )
    /
    state.descentCount;


  // =======================================================
  // LEVEL 3: FINAL REGRESSION
  // =======================================================

  if (state.deployDetected) {

    double temporaryCenter =
      (
        state.deployDetectIndex
        / 1000.0
      )
      / 2.0;

    solveLevel3Coast(
      temporaryCenter
    );

    bool found =
      findDeployment();

    if (!found) {

      state.deployTime =
        state.deployDetectIndex
        / 1000.0;

      state.deployAltitude =
        level3CoastHeight(
          state.deployTime
        );
    }

    uint32_t removeStart =
      (uint32_t)
      ceil(
        state.deployTime
        * 1000.0
      );

    uint32_t removeEnd =
      state.deployDetectIndex;

    if (removeStart <= removeEnd) {

      for (
        uint32_t index =
          removeStart;

        index <= removeEnd;

        index++
      ) {

        float rt =
          index / 1000.0f;

        float rh =
          state.history[
            index % 512
          ];

        removeLevel3Coast(
          rt,
          rh
        );
      }
    }

    double finalCenter =
      state.deployTime / 2.0;

    solveLevel3Coast(
      finalCenter
    );

    findDeployment();
  }


  // =======================================================
  // LEVEL 2: CENTERED-TIME QUADRATIC
  // =======================================================

  double N =
    state.coastCount;

  double center =
    3.9995;

  double S1 =
    state.coastSumT -
    center * N;

  double S2 =
    state.coastSumT2 -
    2.0 * center * state.coastSumT
    +
    center * center * N;

  double S3 =
    state.sumT3 -
    3.0 * center * state.coastSumT2
    +
    3.0 * center * center * state.coastSumT
    -
    center * center * center * N;

  double S4 =
    state.sumT4 -
    4.0 * center * state.sumT3
    +
    6.0 * center * center * state.coastSumT2
    -
    4.0 * center * center * center
    * state.coastSumT
    +
    center * center * center * center
    * N;

  double XH1 =
    state.coastSumTH -
    center * state.coastSumH;

  double XH2 =
    state.sumT2H -
    2.0 * center * state.coastSumTH
    +
    center * center * state.coastSumH;

  double D =
    N * (S2 * S4 - S3 * S3)
    -
    S1 * (S1 * S4 - S2 * S3)
    +
    S2 * (S1 * S3 - S2 * S2);

  double Da =
    state.coastSumH
    * (S2 * S4 - S3 * S3)
    -
    S1 * (XH1 * S4 - S3 * XH2)
    +
    S2 * (XH1 * S3 - S2 * XH2);

  double Db =
    N * (XH1 * S4 - S3 * XH2)
    -
    state.coastSumH
    * (S1 * S4 - S2 * S3)
    +
    S2 * (S1 * XH2 - XH1 * S2);

  double Dc =
    N * (S2 * XH2 - XH1 * S3)
    -
    S1 * (S1 * XH2 - XH1 * S2)
    +
    state.coastSumH
    * (S1 * S3 - S2 * S2);

  state.coastA =
    Da / D;

  state.coastB =
    Db / D;

  state.coastC =
    Dc / D;


  // =======================================================
  // PRINT RECEIVING INFORMATION
  // =======================================================

  Serial.println("RECEIVING COMPLETE");

  Serial.print("Readings: ");
  Serial.println(state.readingsReceived);

  Serial.print("Valid readings: ");
  Serial.println(state.validReadings);

  Serial.print("Glitches: ");
  Serial.println(state.glitchCount);

  Serial.print("Descent count: ");
  Serial.println(state.descentCount);

  Serial.print("Coast count: ");
  Serial.println(state.coastCount);

  Serial.print("Coast SumT: ");
  Serial.println(state.coastSumT, 3);

  Serial.print("Coast SumH: ");
  Serial.println(state.coastSumH, 3);

  Serial.print("Coast SumTH: ");
  Serial.println(state.coastSumTH, 3);

  Serial.print("Coast SumT2: ");
  Serial.println(state.coastSumT2, 3);

  Serial.print("SumT: ");
  Serial.println(state.sumT, 3);

  Serial.print("SumH: ");
  Serial.println(state.sumH, 3);

  Serial.print("SumTH: ");
  Serial.println(state.sumTH, 3);

  Serial.print("SumT2: ");
  Serial.println(state.sumT2, 3);

  Serial.print("SumT3: ");
  Serial.println(state.sumT3, 3);

  Serial.print("SumT4: ");
  Serial.println(state.sumT4, 3);

  Serial.print("SumT2H: ");
  Serial.println(state.sumT2H, 3);

  Serial.print("Worst cycles: ");
  Serial.println(state.worstCycles);

  Serial.print("Worst reading index: ");
  Serial.println(state.worstReadingIndex);

  Serial.print("State bytes: ");
  Serial.println(sizeof(RocketState));
}


// =========================================================
// LOOP
// =========================================================

void loop() {

  if (Serial.available()) {

    String command =
      Serial.readStringUntil('\n');

    command.trim();


    // =====================================================
    // LEVEL 5: STATS
    // =====================================================

    if (command == "STATS") {

      Serial.print("BYTES: ");
      Serial.println(sizeof(RocketState));

      Serial.print("WORST_CYCLES: ");
      Serial.println(state.worstCycles);

      Serial.print("WORST_READING: ");
      Serial.println(state.worstReadingIndex);

      Serial.print("READINGS: ");
      Serial.println(state.readingsReceived);

      Serial.print("VALID_READINGS: ");
      Serial.println(state.validReadings);

      Serial.print("GLITCHES: ");
      Serial.println(state.glitchCount);

      Serial.print("CYCLE_BUDGET: ");
      Serial.println(CYCLE_BUDGET);

      if (state.worstCycles <= CYCLE_BUDGET &&
          sizeof(RocketState) <= 4096) {

        Serial.println("LEVEL 5: PASS");
      }

      else {

        Serial.println("LEVEL 5: FAIL");
      }
    }


    // =====================================================
    // DESCENT
    // =====================================================

    else if (command == "DESCENT") {

      uint32_t start =
        ESP.getCycleCount();

      double result =
        state.descentB;

      uint32_t end =
        ESP.getCycleCount();

      uint32_t cycles =
        end - start;

      Serial.print("DESCENT: ");
      Serial.println(result, 3);

      Serial.print("CYCLES: ");
      Serial.println(cycles);
    }


    // =====================================================
    // LAND
    // =====================================================

    else if (command == "LAND") {

      uint32_t start =
        ESP.getCycleCount();

      double landTime =
        -state.descentA
        /
        state.descentB;

      uint32_t end =
        ESP.getCycleCount();

      uint32_t cycles =
        end - start;

      Serial.print("LAND: ");
      Serial.println(landTime, 3);

      Serial.print("CYCLES: ");
      Serial.println(cycles);
    }


    // =====================================================
    // GRAVITY
    // =====================================================

    else if (command == "G") {

      uint32_t start =
        ESP.getCycleCount();

      double G =
        -2.0 * state.coastC;

      uint32_t end =
        ESP.getCycleCount();

      uint32_t cycles =
        end - start;

      Serial.print("G: ");
      Serial.println(G, 3);

      Serial.print("CYCLES: ");
      Serial.println(cycles);
    }


    // =====================================================
    // APOGEE
    // =====================================================

    else if (command == "APOGEE") {

      uint32_t start =
        ESP.getCycleCount();

      double apogeeX =
        -state.coastB
        /
        (2.0 * state.coastC);

      double apogeeTime =
        apogeeX
        + 3.9995;

      double apogeeHeight =
        state.coastA
        +
        state.coastB * apogeeX
        +
        state.coastC
        * apogeeX
        * apogeeX;

      uint32_t end =
        ESP.getCycleCount();

      uint32_t cycles =
        end - start;

      Serial.print("APOGEE: ");
      Serial.print(apogeeTime, 3);

      Serial.print(" ");

      Serial.println(apogeeHeight, 3);

      Serial.print("CYCLES: ");
      Serial.println(cycles);
    }


    // =====================================================
    // LEVEL 3: DEPLOY
    // =====================================================

    else if (command == "DEPLOY") {

      uint32_t start =
        ESP.getCycleCount();

      double deployT =
        state.deployTime;

      double deployH =
        state.deployAltitude;

      uint32_t end =
        ESP.getCycleCount();

      uint32_t cycles =
        end - start;

      Serial.print("DEPLOY: ");
      Serial.print(deployT, 3);

      Serial.print(" ");

      Serial.println(deployH, 3);

      Serial.print("CYCLES: ");
      Serial.println(cycles);
    }


    // =====================================================
    // LEVEL 4: GLITCHES
    // =====================================================

    else if (command == "GLITCHES") {

      uint32_t start =
        ESP.getCycleCount();

      uint32_t glitches =
        state.glitchCount;

      uint32_t end =
        ESP.getCycleCount();

      Serial.println(glitches);

      Serial.print("CYCLES: ");
      Serial.println(end - start);
    }

    // =====================================================
    // LEVEL 3: ALT t
    // =====================================================

    else if (command.startsWith("ALT ")) {

      uint32_t start =
        ESP.getCycleCount();

      String argument =
        command.substring(4);

      argument.trim();

      char *endPtr;

      double requestedTime =
        strtod(
          argument.c_str(),
          &endPtr
        );

      bool valid =
        argument.length() > 0
        &&
        *endPtr == '\0'
        &&
        !isnan(requestedTime)
        &&
        !isinf(requestedTime)
        &&
        requestedTime >= 0.0
        &&
        requestedTime <= 100.0;

      if (!valid) {

        uint32_t end =
          ESP.getCycleCount();

        Serial.println("ERR");

        Serial.print("CYCLES: ");
        Serial.println(
          end - start
        );

        return;
      }

      double altitude;

      if (requestedTime <=
          state.deployTime) {

        altitude =
          level3CoastHeight(
            requestedTime
          );
      }

      else {

        altitude =
          state.descentA
          +
          state.descentB
          * requestedTime;
      }

      uint32_t end =
        ESP.getCycleCount();

      Serial.print("ALT: ");
      Serial.println(
        altitude,
        3
      );

      Serial.print("CYCLES: ");
      Serial.println(
        end - start
      );
    }


    // =====================================================
    // UNKNOWN COMMAND
    // =====================================================

    else {

      uint32_t start =
        ESP.getCycleCount();

      Serial.println("ERR");

      uint32_t end =
        ESP.getCycleCount();

      Serial.print("CYCLES: ");
      Serial.println(end - start);
    }
  }
}