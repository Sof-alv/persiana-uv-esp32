#pragma once

#include <Arduino.h>
#include <AccelStepper.h>
#include <freertos/FreeRTOS.h>
#include <freertos/queue.h>
#include <freertos/task.h>

struct MotorStatus {
  long position;
  long target;
  bool moving;
  int percent;
};

class PersianaMotor {
 public:
  PersianaMotor(uint8_t in1, uint8_t in2, uint8_t in3, uint8_t in4,
                long minSteps, long maxSteps, float maxSpeed, float acceleration);

  bool begin();
  void moveToPercent(int percent, bool force = false);
  void stop();
  void setZero();

  MotorStatus getStatus() const;
  int getTargetPercent() const { return targetPercent_; }
  long percentToSteps(int percent) const;

 private:
  enum class CmdType { GO_TO, STOP_MOTOR, SET_ZERO };
  struct MotorCommand {
    CmdType type;
    long targetSteps;
  };

  static void taskEntry(void* param);
  void taskLoop();
  void sendCommand(CmdType type, long targetSteps = 0);

  AccelStepper stepper_;
  long minSteps_;
  long maxSteps_;
  float maxSpeed_;
  float acceleration_;
  int targetPercent_ = 0;

  QueueHandle_t commandQueue_ = nullptr;
  QueueHandle_t statusQueue_ = nullptr;
};
