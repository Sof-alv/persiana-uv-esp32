#include "persiana_motor.h"

PersianaMotor::PersianaMotor(uint8_t in1, uint8_t in2, uint8_t in3, uint8_t in4,
                             long minSteps, long maxSteps, float maxSpeed,
                             float acceleration)
    : stepper_(AccelStepper::HALF4WIRE, in1, in3, in2, in4),
      minSteps_(minSteps),
      maxSteps_(maxSteps),
      maxSpeed_(maxSpeed),
      acceleration_(acceleration) {}

bool PersianaMotor::begin() {
  commandQueue_ = xQueueCreate(1, sizeof(MotorCommand));
  statusQueue_ = xQueueCreate(1, sizeof(MotorStatus));
  if (!commandQueue_ || !statusQueue_) {
    return false;
  }

  return xTaskCreate(taskEntry, "motorTask", 4096, this, 2, nullptr) == pdPASS;
}

long PersianaMotor::percentToSteps(int percent) const {
  int clamped = constrain(percent, 0, 100);
  return map(clamped, 0, 100, minSteps_, maxSteps_);
}

void PersianaMotor::sendCommand(CmdType type, long targetSteps) {
  MotorCommand cmd{type, constrain(targetSteps, minSteps_, maxSteps_)};
  xQueueOverwrite(commandQueue_, &cmd);
}

void PersianaMotor::moveToPercent(int percent, bool force) {
  percent = constrain(percent, 0, 100);
  if (force || percent != targetPercent_) {
    targetPercent_ = percent;
    long pasos = percentToSteps(targetPercent_);
    sendCommand(CmdType::GO_TO, pasos);
    Serial.printf("[MOTOR] Objetivo -> %d%% (%ld / %ld pasos)\n",
                  targetPercent_, pasos, maxSteps_);
  }
}

void PersianaMotor::stop() {
  sendCommand(CmdType::STOP_MOTOR);
}

void PersianaMotor::setZero() {
  targetPercent_ = 0;
  sendCommand(CmdType::SET_ZERO);
}

MotorStatus PersianaMotor::getStatus() const {
  MotorStatus st{0, 0, false, 0};
  if (statusQueue_ && xQueuePeek(statusQueue_, &st, 0) == pdTRUE) {
    return st;
  }
  return st;
}

void PersianaMotor::taskEntry(void* param) {
  static_cast<PersianaMotor*>(param)->taskLoop();
}

void PersianaMotor::taskLoop() {
  stepper_.setMaxSpeed(maxSpeed_);
  stepper_.setAcceleration(acceleration_);
  stepper_.setCurrentPosition(0);
  stepper_.disableOutputs();

  bool outputsEnabled = false;
  uint32_t lastStatusMs = 0;

  for (;;) {
    MotorCommand cmd{};
    if (xQueueReceive(commandQueue_, &cmd, 0) == pdTRUE) {
      switch (cmd.type) {
        case CmdType::GO_TO:
          if (cmd.targetSteps != stepper_.currentPosition()) {
            stepper_.enableOutputs();
            outputsEnabled = true;
          }
          stepper_.moveTo(cmd.targetSteps);
          break;
        case CmdType::STOP_MOTOR:
          stepper_.stop();
          stepper_.moveTo(stepper_.currentPosition());
          break;
        case CmdType::SET_ZERO:
          if (stepper_.distanceToGo() == 0 && stepper_.speed() == 0) {
            stepper_.setCurrentPosition(0);
          }
          break;
      }
    }

    stepper_.run();

    bool moving = (stepper_.distanceToGo() != 0) || (stepper_.speed() != 0);
    if (!moving && outputsEnabled) {
      stepper_.disableOutputs();
      outputsEnabled = false;
    }

    uint32_t now = millis();
    if (now - lastStatusMs >= 50) {
      lastStatusMs = now;
      int pct = map(stepper_.currentPosition(), minSteps_, maxSteps_, 0, 100);
      pct = constrain(pct, 0, 100);
      MotorStatus st{stepper_.currentPosition(), stepper_.targetPosition(), moving, pct};
      xQueueOverwrite(statusQueue_, &st);
    }

    vTaskDelay(1);
  }
}
