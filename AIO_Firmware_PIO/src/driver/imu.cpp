#include "imu.h"
#include "common.h"

const char *active_type_info[] = {"TURN_RIGHT", "RETURN",
                                  "TURN_LEFT", "UP",
                                  "DOWN", "GO_FORWORD",
                                  "SHAKE", "UNKNOWN"};

IMU::IMU()
{
    action_info.isValid = false;
    action_info.active = ACTIVE_TYPE::UNKNOWN;
    action_info.long_time = true;
    this->order = 0; // 表示方位
}

void IMU::init(uint8_t order, uint8_t auto_calibration,
               SysMpuConfig *mpu_cfg)
{
    this->setOrder(order); // 设置方向
    Wire.begin(IMU_I2C_SDA, IMU_I2C_SCL);
    Wire.setClock(400000);
    unsigned long timeout = 5000;
    unsigned long preMillis = GET_SYS_MILLIS();
    // mpu = MPU6050(0x68, &Wire);
    mpu = MPU6050(0x68);
    while (!mpu.testConnection() && !doDelayMillisTime(timeout, &preMillis, false))
        ;

    if (!mpu.testConnection())
    {
        Serial.print(F("Unable to connect to MPU6050.\n"));
        return;
    }

    Serial.print(F("Initialization MPU6050 now, Please don't move.\n"));
    mpu.initialize();

    if (auto_calibration == 0)
    {
        // supply your own gyro offsets here, scaled for min sensitivity
        mpu.setXGyroOffset(mpu_cfg->x_gyro_offset);
        mpu.setYGyroOffset(mpu_cfg->y_gyro_offset);
        mpu.setZGyroOffset(mpu_cfg->z_gyro_offset);
        mpu.setXAccelOffset(mpu_cfg->x_accel_offset);
        mpu.setYAccelOffset(mpu_cfg->y_accel_offset);
        mpu.setZAccelOffset(mpu_cfg->z_accel_offset); // 1688 factory default for my test chip
    }
    else
    {
        // 启动自动校准
        // 7次循环自动校正
        mpu.CalibrateAccel(7);
        mpu.CalibrateGyro(7);
        mpu.PrintActiveOffsets();

        mpu_cfg->x_gyro_offset = mpu.getXGyroOffset();
        mpu_cfg->y_gyro_offset = mpu.getYGyroOffset();
        mpu_cfg->z_gyro_offset = mpu.getZGyroOffset();
        mpu_cfg->x_accel_offset = mpu.getXAccelOffset();
        mpu_cfg->y_accel_offset = mpu.getYAccelOffset();
        mpu_cfg->z_accel_offset = mpu.getZAccelOffset();
    }

    Serial.print(F("Initialization MPU6050 success.\n"));
}

void IMU::setOrder(uint8_t order) // 设置方向
{
    this->order = order; // 表示方位
}

bool IMU::Encoder_GetIsPush(void)
{
#ifdef PEAK
    return (digitalRead(CONFIG_ENCODER_PUSH_PIN) == LOW);
#else
    return false;
#endif
}

ImuAction *IMU::getAction(ImuPitchMode pitch_mode)
{
    if (action_info.isValid)
    {
        return &action_info;
    }

    constexpr int tilt_threshold = 4000;
    constexpr int pitch_release_threshold = 2500;
    constexpr int shake_threshold = 1000;
    constexpr uint8_t return_hold_samples = 3;

    getVirtureMotion6(&action_info);
    const int pitch = abs(action_info.v_ax);
    const int roll = abs(action_info.v_ay);
    if (pitch <= pitch_release_threshold)
    {
        latched_pitch = UNKNOWN;
    }

    ACTIVE_TYPE action = UNKNOWN;
    if (pitch > tilt_threshold && pitch >= roll)
    {
        const ACTIVE_TYPE direction = action_info.v_ax > 0 ? UP : DOWN;
        if (direction != latched_pitch)
        {
            action = direction;
            if (direction == DOWN)
            {
                if (pitch_mode != ImuPitchMode::Directional || ++down_samples >= return_hold_samples)
                {
                    action = RETURN;
                    latched_pitch = DOWN;
                }
            }
            else if (pitch_mode != ImuPitchMode::Directional)
            {
                action = pitch_mode == ImuPitchMode::Submenu ? UP : GO_FORWORD;
                latched_pitch = UP;
            }
        }
    }
    else if (roll > tilt_threshold)
    {
        action = action_info.v_ay > 0 ? TURN_LEFT : TURN_RIGHT;
    }
    else if (pitch > shake_threshold || roll > shake_threshold)
    {
        action = SHAKE;
    }

    if (action != DOWN)
    {
        down_samples = 0;
    }

    action_info.active = action;
    action_info.isValid = action != UNKNOWN;
    switch (action)
    {
    case GO_FORWORD:
    case UP:
        rgb_flash(0, 255, 0);
        break;
    case RETURN:
        rgb_flash(255, 96, 0);
        break;
    case TURN_LEFT:
        rgb_flash(0, 96, 255);
        break;
    case TURN_RIGHT:
        rgb_flash(170, 0, 255);
        break;
    case DOWN:
        rgb_flash(255, 0, 0);
        break;
    default:
        break;
    }
    return &action_info;
}

void IMU::getVirtureMotion6(ImuAction *action_info)
{
    mpu.getMotion6(&(action_info->v_ax), &(action_info->v_ay),
                   &(action_info->v_az), &(action_info->v_gx),
                   &(action_info->v_gy), &(action_info->v_gz));

    if (order & X_DIR_TYPE)
    {
        action_info->v_ax = -action_info->v_ax;
        action_info->v_gx = -action_info->v_gx;
    }

    if (order & Y_DIR_TYPE)
    {
        action_info->v_ay = -action_info->v_ay;
        action_info->v_gy = -action_info->v_gy;
    }

    if (order & Z_DIR_TYPE)
    {
        action_info->v_az = -action_info->v_az;
        action_info->v_gz = -action_info->v_gz;
    }

    if (order & XY_DIR_TYPE)
    {
        int16_t swap_tmp;
        swap_tmp = action_info->v_ax;
        action_info->v_ax = action_info->v_ay;
        action_info->v_ay = swap_tmp;
        swap_tmp = action_info->v_gx;
        action_info->v_gx = action_info->v_gy;
        action_info->v_gy = swap_tmp;
    }
}