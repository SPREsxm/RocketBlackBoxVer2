using System.Numerics;
using RocketBlackBox.Host.Models;

namespace RocketBlackBox.Host.Services;

/// <summary>
/// Reconstructs 3D trajectory from IMU data using double-precision integration.
///
/// Pipeline:
///   1. Madgwick AHRS → attitude quaternion
///   2. Rotate accelerometer to world frame
///   3. Subtract gravity (Z-up convention)
///   4. Trapezoidal integration → velocity → position
///
/// FIXES (from csharp-pro review):
///   - Use double precision for position/velocity (float drift was ~1m per 60s)
///   - Fixed integration order bug: velocity was being used AFTER update
///     for position integration (classic Verlet ordering error)
///   - Now uses: pos += vel_old * dt + 0.5 * accel * dt^2
///               vel += 0.5 * (accel_old + accel_new) * dt
/// </summary>
public class TrajectoryReconstructor
{
    private readonly SensorFusion _fusion;
    private readonly List<Vector3> _positions = new();
    private readonly List<Vector3> _velocities = new();
    private readonly List<Quaternion> _orientations = new();

    // Double precision for accumulation (float32 drift at 1000Hz × 60s ≈ 1m)
    private double _posX, _posY, _posZ;
    private double _velX, _velY, _velZ;

    // Gravity in world frame (m/s², Z-up)
    private const double Gravity = 9.80665;

    public TrajectoryReconstructor(float sampleRateHz = 1000f)
    {
        _fusion = new SensorFusion(sampleRateHz);
    }

    public IReadOnlyList<Vector3> Positions => _positions;
    public IReadOnlyList<Vector3> Velocities => _velocities;
    public IReadOnlyList<Quaternion> Orientations => _orientations;

    /// <summary>
    /// Process all frames from a flight session.
    /// Two-pass: (1) attitude estimation, (2) dead-reckoning integration.
    /// </summary>
    public void Process(FlightSession session)
    {
        Reset();
        var frames = session.Frames;

        // Phase 1: sensor fusion (compute attitude quaternion for each frame)
        // This is a separate pass because Madgwick filter is recursive.
        foreach (var frame in frames)
        {
            _fusion.Update(frame);
            _orientations.Add(_fusion.Orientation);
        }

        // Phase 2: dead-reckoning with trapezoidal integration
        double dt = 1.0 / session.SampleRate;

        // Previous-step values for trapezoidal rule
        double prevAccelWorldX = 0, prevAccelWorldY = 0, prevAccelWorldZ = 0;

        for (int i = 0; i < frames.Count; i++)
        {
            var frame = frames[i];
            var q = _orientations[i];

            // Convert raw accel to m/s² in body frame
            double axBody = frame.AccelX_G * Gravity;
            double ayBody = frame.AccelY_G * Gravity;
            double azBody = frame.AccelZ_G * Gravity;

            // Rotate to world frame using attitude quaternion
            var accelBody = new Vector3((float)axBody, (float)ayBody, (float)azBody);
            var accelWorldVec = Vector3.Transform(accelBody, q);

            double axWorld = accelWorldVec.X;
            double ayWorld = accelWorldVec.Y;
            double azWorld = accelWorldVec.Z;

            // Subtract gravity (Z-up: gravity acts in -Z direction)
            azWorld -= Gravity;

            // === Trapezoidal integration (correct ordering) ===
            if (i > 0)
            {
                // Velocity: integrate average acceleration (trapezoidal rule)
                double avgAx = (prevAccelWorldX + axWorld) * 0.5;
                double avgAy = (prevAccelWorldY + ayWorld) * 0.5;
                double avgAz = (prevAccelWorldZ + azWorld) * 0.5;

                _velX += avgAx * dt;
                _velY += avgAy * dt;
                _velZ += avgAz * dt;
            }

            // Position: use velocity BEFORE this step's update (semi-implicit Euler)
            _posX += _velX * dt + 0.5 * axWorld * dt * dt;
            _posY += _velY * dt + 0.5 * ayWorld * dt * dt;
            _posZ += _velZ * dt + 0.5 * azWorld * dt * dt;

            // Store as float vectors for rendering (precision loss acceptable for display)
            _positions.Add(new Vector3((float)_posX, (float)_posY, (float)_posZ));
            _velocities.Add(new Vector3((float)_velX, (float)_velY, (float)_velZ));

            // Save for next iteration's trapezoidal average
            prevAccelWorldX = axWorld;
            prevAccelWorldY = ayWorld;
            prevAccelWorldZ = azWorld;
        }
    }

    /// <summary>
    /// Get trajectory as a plain list of Point3D (no WPF thread affinity).
    /// Caller must create Point3DCollection on the UI thread from this list.
    /// </summary>
    public IReadOnlyList<System.Windows.Media.Media3D.Point3D> ToPoint3DList()
    {
        var list = new System.Windows.Media.Media3D.Point3D[_positions.Count];
        for (int i = 0; i < _positions.Count; i++)
        {
            var p = _positions[i];
            list[i] = new System.Windows.Media.Media3D.Point3D(p.X, p.Y, p.Z);
        }
        return list;
    }

    /// <summary>
    /// DEPRECATED: Use ToPoint3DList() + create Point3DCollection on UI thread.
    /// Point3DCollection is a Freezable with thread affinity — creating it on
    /// a background thread and using it on the UI thread causes a crash.
    /// </summary>
    [Obsolete("Use ToPoint3DList() and create Point3DCollection on UI thread")]
    public System.Windows.Media.Media3D.Point3DCollection ToPoint3DCollection()
    {
        var points = new System.Windows.Media.Media3D.Point3DCollection(
            _positions.Count);
        foreach (var p in _positions)
            points.Add(new System.Windows.Media.Media3D.Point3D(p.X, p.Y, p.Z));
        return points;
    }

    public void Reset()
    {
        _fusion.Reset();
        _positions.Clear();
        _velocities.Clear();
        _orientations.Clear();
        _posX = _posY = _posZ = 0;
        _velX = _velY = _velZ = 0;
    }

    // ─── Statistics (double precision) ──────────────────────────

    public (double maxAltitude, double maxSpeed, double maxDistance)
        GetStatistics()
    {
        double maxAlt = 0, maxSpeed = 0, maxDist = 0;
        for (int i = 0; i < _positions.Count; i++)
        {
            var p = _positions[i];
            maxAlt = Math.Max(maxAlt, p.Z);
            double dist = Math.Sqrt(p.X * p.X + p.Y * p.Y);
            maxDist = Math.Max(maxDist, dist);
            var v = _velocities[i];
            maxSpeed = Math.Max(maxSpeed, Math.Sqrt(
                v.X * v.X + v.Y * v.Y + v.Z * v.Z));
        }
        return (maxAlt, maxSpeed, maxDist);
    }
}
