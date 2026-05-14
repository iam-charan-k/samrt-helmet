/* =========================================================
   SMART HELMET SYSTEM
   STM32F446RE + HAL DRIVER

   FEATURES
   ---------------------------------------------------------
   1. MPU6050 Tilt Detection
      -> RED LED ON
      -> BUZZER ON

   2. Ultrasonic Obstacle Detection
      -> YELLOW LED ON

   3. Fall Detection
      -> RED LED + BUZZER ON
      -> Latched until RESET button pressed

   4. Emergency Button
      -> Manual emergency alarm

   UART OUTPUT ENABLED

   ---------------------------------------------------------
   PIN CONFIGURATION
   ---------------------------------------------------------
   PA5  -> HC-SR04 TRIG

   PA0  -> HC-SR04 ECHO (TIM2 CH1)

   PB0  -> RED LED
   PB1  -> YELLOW LED
   PB2  -> BUZZER

   PC13 -> RESET BUTTON (ACTIVE LOW)
   PC14 -> EMERGENCY BUTTON (ACTIVE LOW)

   PB8  -> I2C1 SCL
   PB9  -> I2C1 SDA

   PA2  -> USART2 TX
   PA3  -> USART2 RX
========================================================= */

#include "main.h"
#include <stdio.h>
#include <string.h>
#include <math.h>

/* =========================================================
   HANDLES
========================================================= */

I2C_HandleTypeDef hi2c1;
UART_HandleTypeDef huart2;
TIM_HandleTypeDef htim2;

/* =========================================================
   MPU6050 DEFINITIONS
========================================================= */

#define MPU6050_ADDR          (0x68 << 1)
#define MPU6050_PWR_MGMT_1    0x6B
#define MPU6050_ACCEL_XOUT_H  0x3B

/* =========================================================
   GLOBAL VARIABLES
========================================================= */

char txBuffer[200];

uint32_t IC_Val1 = 0;
uint32_t IC_Val2 = 0;
uint32_t Difference = 0;

uint8_t Is_First_Captured = 0;

float Distance = 0;

int16_t Accel_X_RAW;
int16_t Accel_Y_RAW;
int16_t Accel_Z_RAW;

float Ax, Ay, Az;
float Roll, Pitch;

uint8_t FallDetected = 0;

/* =========================================================
   FUNCTION PROTOTYPES
========================================================= */

void SystemClock_Config(void);

static void MX_GPIO_Init(void);
static void MX_USART2_UART_Init(void);
static void MX_I2C1_Init(void);
static void MX_TIM2_Init(void);

void MPU6050_Init(void);
void MPU6050_Read_Accel(void);

void HCSR04_Trigger(void);

void UART_Send(char *msg);

/* =========================================================
   UART SEND
========================================================= */

void UART_Send(char *msg)
{
    HAL_UART_Transmit(&huart2,
                      (uint8_t*)msg,
                      strlen(msg),
                      HAL_MAX_DELAY);
}

/* =========================================================
   MPU6050 INIT
========================================================= */

void MPU6050_Init(void)
{
    uint8_t check;
    uint8_t Data;

    HAL_I2C_Mem_Read(&hi2c1,
                     MPU6050_ADDR,
                     0x75,
                     1,
                     &check,
                     1,
                     1000);

    if(check == 0x68)
    {
        Data = 0;

        HAL_I2C_Mem_Write(&hi2c1,
                          MPU6050_ADDR,
                          MPU6050_PWR_MGMT_1,
                          1,
                          &Data,
                          1,
                          1000);

        UART_Send("MPU6050 READY\r\n");
    }
    else
    {
        UART_Send("MPU6050 ERROR\r\n");
    }
}

/* =========================================================
   MPU6050 READ ACCEL
========================================================= */

void MPU6050_Read_Accel(void)
{
    uint8_t Rec_Data[6];

    HAL_I2C_Mem_Read(&hi2c1,
                     MPU6050_ADDR,
                     MPU6050_ACCEL_XOUT_H,
                     1,
                     Rec_Data,
                     6,
                     1000);

    Accel_X_RAW = (int16_t)(Rec_Data[0] << 8 | Rec_Data[1]);
    Accel_Y_RAW = (int16_t)(Rec_Data[2] << 8 | Rec_Data[3]);
    Accel_Z_RAW = (int16_t)(Rec_Data[4] << 8 | Rec_Data[5]);

    Ax = Accel_X_RAW / 16384.0;
    Ay = Accel_Y_RAW / 16384.0;
    Az = Accel_Z_RAW / 16384.0;

    Roll = atan(Ay / sqrt(Ax * Ax + Az * Az)) * 180 / M_PI;

    Pitch = atan(-Ax / sqrt(Ay * Ay + Az * Az)) * 180 / M_PI;
}

/* =========================================================
   HC-SR04 TRIGGER
========================================================= */

void HCSR04_Trigger(void)
{
    HAL_GPIO_WritePin(GPIOA,
                      GPIO_PIN_5,
                      GPIO_PIN_RESET);

    HAL_Delay(1);

    HAL_GPIO_WritePin(GPIOA,
                      GPIO_PIN_5,
                      GPIO_PIN_SET);

    for(volatile int i=0;i<30;i++);

    HAL_GPIO_WritePin(GPIOA,
                      GPIO_PIN_5,
                      GPIO_PIN_RESET);

    HAL_TIM_IC_Start_IT(&htim2,
                        TIM_CHANNEL_1);
}

/* =========================================================
   TIMER INPUT CAPTURE CALLBACK
========================================================= */

void HAL_TIM_IC_CaptureCallback(TIM_HandleTypeDef *htim)
{
    if(htim->Channel == HAL_TIM_ACTIVE_CHANNEL_1)
    {
        if(Is_First_Captured == 0)
        {
            IC_Val1 = HAL_TIM_ReadCapturedValue(htim,
                                                TIM_CHANNEL_1);

            Is_First_Captured = 1;

            __HAL_TIM_SET_CAPTUREPOLARITY(htim,
                                          TIM_CHANNEL_1,
                                          TIM_INPUTCHANNELPOLARITY_FALLING);
        }
        else
        {
            IC_Val2 = HAL_TIM_ReadCapturedValue(htim,
                                                TIM_CHANNEL_1);

            __HAL_TIM_SET_COUNTER(htim, 0);

            if(IC_Val2 > IC_Val1)
            {
                Difference = IC_Val2 - IC_Val1;
            }
            else
            {
                Difference = (0xFFFF - IC_Val1) + IC_Val2;
            }

            Distance = Difference * 0.034 / 2;

            Is_First_Captured = 0;

            __HAL_TIM_SET_CAPTUREPOLARITY(htim,
                                          TIM_CHANNEL_1,
                                          TIM_INPUTCHANNELPOLARITY_RISING);

            HAL_TIM_IC_Stop_IT(&htim2,
                               TIM_CHANNEL_1);
        }
    }
}

/* =========================================================
   MAIN FUNCTION
========================================================= */

int main(void)
{
    HAL_Init();

    SystemClock_Config();

    MX_GPIO_Init();
    MX_USART2_UART_Init();
    MX_I2C1_Init();
    MX_TIM2_Init();

    MPU6050_Init();

    UART_Send("SMART HELMET SYSTEM STARTED\r\n");

    while(1)
    {
        /* =====================================
           READ MPU6050
        ===================================== */

        MPU6050_Read_Accel();

        /* =====================================
           READ ULTRASONIC
        ===================================== */

        HCSR04_Trigger();

        HAL_Delay(100);

        /* =====================================
           UART PRINT
        ===================================== */

        sprintf(txBuffer,
                "DIST=%.2f cm | ROLL=%.2f | PITCH=%.2f\r\n",
                Distance,
                Roll,
                Pitch);

        UART_Send(txBuffer);

        /* =====================================
           OBSTACLE DETECTION
        ===================================== */

        if(Distance < 20)
        {
            HAL_GPIO_WritePin(GPIOB,
                              GPIO_PIN_1,
                              GPIO_PIN_SET);

            UART_Send("OBSTACLE DETECTED\r\n");
        }
        else
        {
            HAL_GPIO_WritePin(GPIOB,
                              GPIO_PIN_1,
                              GPIO_PIN_RESET);
        }

        /* =====================================
           TILT DETECTION
        ===================================== */

        if(fabs(Roll) > 30 || fabs(Pitch) > 30)
        {
            HAL_GPIO_WritePin(GPIOB,
                              GPIO_PIN_0,
                              GPIO_PIN_SET);

            HAL_GPIO_WritePin(GPIOB,
                              GPIO_PIN_2,
                              GPIO_PIN_SET);

            UART_Send("TILT DETECTED\r\n");
        }
        else
        {
            if(FallDetected == 0)
            {
                HAL_GPIO_WritePin(GPIOB,
                                  GPIO_PIN_0,
                                  GPIO_PIN_RESET);

                HAL_GPIO_WritePin(GPIOB,
                                  GPIO_PIN_2,
                                  GPIO_PIN_RESET);
            }
        }

        /* =====================================
           FALL DETECTION
        ===================================== */

        if(fabs(Roll) > 60 || fabs(Pitch) > 60)
        {
            FallDetected = 1;

            HAL_GPIO_WritePin(GPIOB,
                              GPIO_PIN_0,
                              GPIO_PIN_SET);

            HAL_GPIO_WritePin(GPIOB,
                              GPIO_PIN_2,
                              GPIO_PIN_SET);

            UART_Send("FALL DETECTED\r\n");
        }

        /* =====================================
           RESET BUTTON
           PC13 ACTIVE LOW
        ===================================== */

        if(HAL_GPIO_ReadPin(GPIOC,
                            GPIO_PIN_13) == GPIO_PIN_RESET)
        {
            FallDetected = 0;

            HAL_GPIO_WritePin(GPIOB,
                              GPIO_PIN_0,
                              GPIO_PIN_RESET);

            HAL_GPIO_WritePin(GPIOB,
                              GPIO_PIN_2,
                              GPIO_PIN_RESET);

            UART_Send("FALL RESET\r\n");

            HAL_Delay(300);
        }

        /* =====================================
           EMERGENCY BUTTON
           PC14 ACTIVE LOW
        ===================================== */

        if(HAL_GPIO_ReadPin(GPIOC,
                            GPIO_PIN_14) == GPIO_PIN_RESET)
        {
            HAL_GPIO_WritePin(GPIOB,
                              GPIO_PIN_0,
                              GPIO_PIN_SET);

            HAL_GPIO_WritePin(GPIOB,
                              GPIO_PIN_2,
                              GPIO_PIN_SET);

            UART_Send("EMERGENCY ALERT\r\n");
        }

        HAL_Delay(200);
    }
}

/* =========================================================
   GPIO INIT
========================================================= */

static void MX_GPIO_Init(void)
{
    __HAL_RCC_GPIOA_CLK_ENABLE();
    __HAL_RCC_GPIOB_CLK_ENABLE();
    __HAL_RCC_GPIOC_CLK_ENABLE();

    GPIO_InitTypeDef GPIO_InitStruct = {0};

    /* =====================================
       PA5 -> TRIG OUTPUT
    ===================================== */

    GPIO_InitStruct.Pin = GPIO_PIN_5;
    GPIO_InitStruct.Mode = GPIO_MODE_OUTPUT_PP;
    GPIO_InitStruct.Pull = GPIO_NOPULL;
    GPIO_InitStruct.Speed = GPIO_SPEED_FREQ_LOW;

    HAL_GPIO_Init(GPIOA,
                  &GPIO_InitStruct);

    /* =====================================
       PB0 PB1 PB2 OUTPUTS
    ===================================== */

    GPIO_InitStruct.Pin = GPIO_PIN_0 |
                          GPIO_PIN_1 |
                          GPIO_PIN_2;

    GPIO_InitStruct.Mode = GPIO_MODE_OUTPUT_PP;
    GPIO_InitStruct.Pull = GPIO_NOPULL;
    GPIO_InitStruct.Speed = GPIO_SPEED_FREQ_LOW;

    HAL_GPIO_Init(GPIOB,
                  &GPIO_InitStruct);

    /* =====================================
       BUTTON INPUTS
    ===================================== */

    GPIO_InitStruct.Pin = GPIO_PIN_13 |
                          GPIO_PIN_14;

    GPIO_InitStruct.Mode = GPIO_MODE_INPUT;
    GPIO_InitStruct.Pull = GPIO_PULLUP;

    HAL_GPIO_Init(GPIOC,
                  &GPIO_InitStruct);
}

/* =========================================================
   USART2 INIT
========================================================= */

static void MX_USART2_UART_Init(void)
{
    __HAL_RCC_USART2_CLK_ENABLE();

    huart2.Instance = USART2;

    huart2.Init.BaudRate = 115200;
    huart2.Init.WordLength = UART_WORDLENGTH_8B;
    huart2.Init.StopBits = UART_STOPBITS_1;
    huart2.Init.Parity = UART_PARITY_NONE;
    huart2.Init.Mode = UART_MODE_TX_RX;
    huart2.Init.HwFlowCtl = UART_HWCONTROL_NONE;
    huart2.Init.OverSampling = UART_OVERSAMPLING_16;

    HAL_UART_Init(&huart2);
}

/* =========================================================
   I2C1 INIT
========================================================= */

static void MX_I2C1_Init(void)
{
    __HAL_RCC_I2C1_CLK_ENABLE();

    hi2c1.Instance = I2C1;

    hi2c1.Init.ClockSpeed = 100000;
    hi2c1.Init.DutyCycle = I2C_DUTYCYCLE_2;
    hi2c1.Init.OwnAddress1 = 0;
    hi2c1.Init.AddressingMode = I2C_ADDRESSINGMODE_7BIT;
    hi2c1.Init.DualAddressMode = I2C_DUALADDRESS_DISABLE;
    hi2c1.Init.OwnAddress2 = 0;
    hi2c1.Init.GeneralCallMode = I2C_GENERALCALL_DISABLE;
    hi2c1.Init.NoStretchMode = I2C_NOSTRETCH_DISABLE;

    HAL_I2C_Init(&hi2c1);
}

/* =========================================================
   TIM2 INIT
========================================================= */

static void MX_TIM2_Init(void)
{
    __HAL_RCC_TIM2_CLK_ENABLE();

    TIM_IC_InitTypeDef sConfigIC = {0};

    htim2.Instance = TIM2;

    htim2.Init.Prescaler = 84 - 1;
    htim2.Init.CounterMode = TIM_COUNTERMODE_UP;
    htim2.Init.Period = 0xFFFF;
    htim2.Init.ClockDivision = TIM_CLOCKDIVISION_DIV1;

    HAL_TIM_IC_Init(&htim2);

    sConfigIC.ICPolarity = TIM_INPUTCHANNELPOLARITY_RISING;
    sConfigIC.ICSelection = TIM_ICSELECTION_DIRECTTI;
    sConfigIC.ICPrescaler = TIM_ICPSC_DIV1;
    sConfigIC.ICFilter = 0;

    HAL_TIM_IC_ConfigChannel(&htim2,
                             &sConfigIC,
                             TIM_CHANNEL_1);
}

/* =========================================================
   SYSTEM CLOCK CONFIG
========================================================= */

void SystemClock_Config(void)
{
}

/* =========================================================
   END OF FILE
========================================================= */
