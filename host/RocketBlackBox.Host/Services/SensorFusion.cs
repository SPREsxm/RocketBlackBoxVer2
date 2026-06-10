using System.Numerics;
using RocketBlackBox.Host.Models;

namespace RocketBlackBox.Host.Services;

/// <summary>
/// Madgwick AHRS sensor fusion for attitude estimation.
///
/// Input:  gyroscope (rad/s) + accelerometer (g) + magnetometer (Gauss)
/// Output: quaternion representing orientation
///
/// Reference: S. Madgwick, "An efficient orientation filter for IMU and MARG arrays"
/// </summary>
public class SensorFusion
{
    private float _beta = 0.1f;     // Algorithm gain (higher = faster convergence)
    private float _samplePeriod;    // Seconds per sample
    private Quaternion _q = Quaternion.Identity;

    public SensorFusion(float sampleRateHz = 1000f, float beta = 0.1f)
    {
        _samplePeriod = 1.0f / sampleRateHz;
        _beta = beta;
    }

    /// <summary>Current orientation quaternion (world frame).</summary>
    public Quaternion Orientation => _q;

    /// <summary>Euler angles: X=Roll, Y=Pitch, Z=Yaw (radians).</summary>
    public Vector3 EulerAngles
    {
        get
        {
            float q0 = _q.W, q1 = _q.X, q2 = _q.Y, q3 = _q.Z;
            return new Vector3(
                MathF.Atan2(2f * (q0 * q1 + q2 * q3),
                            1f - 2f * (q1 * q1 + q2 * q2)),   // Roll
                -MathF.Asin(2f * (q0 * q2 - q3 * q1)),          // Pitch
                MathF.Atan2(2f * (q0 * q3 + q1 * q2),
                            1f - 2f * (q2 * q2 + q3 * q3))     // Yaw
            );
        }
    }

    /// <summary>
    /// Process a sensor frame. Call at 1000 Hz.
    /// Uses gyro + accelerometer only (no magnetometer for now).
    /// </summary>
    public void Update(FlightFrame frame)
    {
        // Convert raw to physical units
        float ax = (float)frame.AccelX_G;
        float ay = (float)frame.AccelY_G;
        float az = (float)frame.AccelZ_G;
        float gx = (float)(frame.GyroX_Dps * Math.PI / 180.0);  // rad/s
        float gy = (float)(frame.GyroY_Dps * Math.PI / 180.0);
        float gz = (float)(frame.GyroZ_Dps * Math.PI / 180.0);

        MadgwickAHRSupdate(gx, gy, gz, ax, ay, az);
    }

    /// <summary>
    /// Reset the filter to identity orientation.
    /// </summary>
    public void Reset()
    {
        _q = Quaternion.Identity;
    }

    // ─── Madgwick algorithm ─────────────────────────────────────

    private void MadgwickAHRSupdate(float gx, float gy, float gz,
                                     float ax, float ay, float az)
    {
        float q0 = _q.W, q1 = _q.X, q2 = _q.Y, q3 = _q.Z;
        float recipNorm;
        float s0, s1, s2, s3;
        float qDot1, qDot2, qDot3, qDot4;

        // Normalize accelerometer
        recipNorm = 1.0f / MathF.Sqrt(ax * ax + ay * ay + az * az);
        ax *= recipNorm;
        ay *= recipNorm;
        az *= recipNorm;

        // Gradient descent objective function
        float f1 = 2f * (q1 * q3 - q0 * q2) - ax;
        float f2 = 2f * (q0 * q1 + q2 * q3) - ay;
        float f3 = 1f - 2f * (q1 * q1 + q2 * q2) - az;

        // Jacobian
        float J11or24 = 2f * q2;
        float J12or23 = 2f * q3;
        float J13or22 = 2f * q0;
        float J14or21 = 2f * q1;
        float J32or14 = 2f * J14or21;  // 4*q1
        float J33or13 = 2f * J13or22;  // 4*q0

        // Gradient
        s0 = J14or21 * f2 - J11or24 * f1;
        s1 = J12or23 * f1 + J13or22 * f2 - J32or14 * f3;
        s2 = J12or23 * f2 - J33or13 * f3 - J13or22 * f1;
        s3 = J14or21 * f1 + J11or24 * f2;

        // Normalize gradient (guard against zero magnitude —
        // occurs when quaternion perfectly matches accelerometer,
        // e.g., at startup with identity orientation.)
        float gradMag = s0 * s0 + s1 * s1 + s2 * s2 + s3 * s3;
        if (gradMag > 1e-12f)
        {
            recipNorm = 1.0f / MathF.Sqrt(gradMag);
            s0 *= recipNorm;
            s1 *= recipNorm;
            s2 *= recipNorm;
            s3 *= recipNorm;
        }
        // else: gradient is zero → no correction needed (quaternion is optimal)

        // Quaternion derivative from gyroscope
        qDot1 = 0.5f * (-q1 * gx - q2 * gy - q3 * gz);
        qDot2 = 0.5f * ( q0 * gx + q2 * gz - q3 * gy);
        qDot3 = 0.5f * ( q0 * gy - q1 * gz + q3 * gx);
        qDot4 = 0.5f * ( q0 * gz + q1 * gy - q2 * gx);

        // Fuse: gyro + accel gradient
        qDot1 -= _beta * s0;
        qDot2 -= _beta * s1;
        qDot3 -= _beta * s2;
        qDot4 -= _beta * s3;

        // Integrate
        q0 += qDot1 * _samplePeriod;
        q1 += qDot2 * _samplePeriod;
        q2 += qDot3 * _samplePeriod;
        q3 += qDot4 * _samplePeriod;

        // Normalize
        recipNorm = 1.0f / MathF.Sqrt(q0 * q0 + q1 * q1 + q2 * q2 + q3 * q3);
        _q = new Quaternion(q1 * recipNorm, q2 * recipNorm,
                            q3 * recipNorm, q0 * recipNorm);
    }
}
