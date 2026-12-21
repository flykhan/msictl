// Pure in-memory tests for fan curve types and validation rules.
// Deliberately does not touch EC hardware (no initialize/status/readCurve calls).

#include "core/fan_controller.h"
#include "core/types.h"

#include <QJsonArray>
#include <QJsonObject>
#include <QString>
#include <QStringList>
#include <QVector>

#include <cstdio>

#define CHECK(cond)                                                                    \
    do {                                                                               \
        if (!(cond)) {                                                                 \
            std::fprintf(stderr, "CHECK failed at %s:%d: %s\n", __FILE__, __LINE__,    \
                         #cond);                                                       \
            return 1;                                                                  \
        }                                                                              \
    } while (0)

using namespace msictl;

namespace {

FanCurve validCpuCurve()
{
    return FanCurve{{40, 50, 60, 70, 80, 90}, {30, 40, 50, 60, 75, 90, 100}};
}

FanCurve validGpuCurve()
{
    return FanCurve{{45, 55, 65, 75, 85, 95}, {0, 10, 20, 35, 50, 70, 100}};
}

bool sameVectors(const QVector<int> &a, const QVector<int> &b)
{
    return a == b;
}

} // namespace

int main()
{
    // ---- FanCurve structural validation ----
    {
        FanCurve valid = validCpuCurve();
        CHECK(valid.isValid());
        CHECK(!FanCurve{}.isValid());

        FanCurve bad = valid;
        bad.temps[1] = bad.temps[0];
        CHECK(!bad.isValid());

        bad = valid;
        bad.temps[0] = 29;
        CHECK(!bad.isValid());

        bad = valid;
        bad.temps[5] = 101;
        CHECK(!bad.isValid());

        bad = valid;
        bad.temps.removeLast();
        CHECK(!bad.isValid());

        bad = valid;
        bad.speeds.removeLast();
        CHECK(!bad.isValid());

        bad = valid;
        bad.speeds[0] = -1;
        CHECK(!bad.isValid());

        bad = valid;
        bad.speeds[6] = 101;
        CHECK(!bad.isValid());
    }

    // ---- JSON round trip ----
    {
        FanCurve curve = validCpuCurve();
        QJsonObject obj = curve.toJson();
        CHECK(obj.value("temps").isArray());
        CHECK(obj.value("speeds").isArray());
        CHECK(obj.value("temps").toArray().size() == 6);
        CHECK(obj.value("speeds").toArray().size() == 7);

        QString err = QStringLiteral("stale");
        FanCurve back = FanCurve::fromJson(obj, &err);
        CHECK(err.isEmpty());
        CHECK(back.isValid());
        CHECK(sameVectors(back.temps, curve.temps));
        CHECK(sameVectors(back.speeds, curve.speeds));

        // No error pointer must also work.
        FanCurve noErr = FanCurve::fromJson(obj);
        CHECK(sameVectors(noErr.temps, curve.temps));
    }

    // ---- Invalid JSON rejection ----
    {
        QString err;
        FanCurve empty = FanCurve::fromJson(QJsonObject{}, &err);
        CHECK(!empty.isValid());
        CHECK(!err.isEmpty());

        QJsonObject obj = validCpuCurve().toJson();

        // Wrong temperature count.
        {
            QJsonObject bad = obj;
            QJsonArray temps = bad.value("temps").toArray();
            temps.removeLast();
            bad.insert("temps", temps);
            err.clear();
            FanCurve c = FanCurve::fromJson(bad, &err);
            CHECK(!c.isValid());
            CHECK(!err.isEmpty());
        }

        // Wrong speed count.
        {
            QJsonObject bad = obj;
            QJsonArray speeds = bad.value("speeds").toArray();
            speeds.append(100);
            bad.insert("speeds", speeds);
            err.clear();
            FanCurve c = FanCurve::fromJson(bad, &err);
            CHECK(!c.isValid());
            CHECK(!err.isEmpty());
        }

        // Non-integer value.
        {
            QJsonObject bad = obj;
            QJsonArray temps = bad.value("temps").toArray();
            temps[0] = 40.5;
            bad.insert("temps", temps);
            err.clear();
            FanCurve c = FanCurve::fromJson(bad, &err);
            CHECK(!c.isValid());
            CHECK(!err.isEmpty());
        }

        // Non-array value.
        {
            QJsonObject bad = obj;
            bad.insert("speeds", 42);
            err.clear();
            FanCurve c = FanCurve::fromJson(bad, &err);
            CHECK(!c.isValid());
            CHECK(!err.isEmpty());
        }

        // Temperatures not strictly increasing.
        {
            QJsonObject bad = obj;
            QJsonArray temps = bad.value("temps").toArray();
            temps[2] = temps[1].toInt();
            bad.insert("temps", temps);
            err.clear();
            FanCurve c = FanCurve::fromJson(bad, &err);
            CHECK(!c.isValid());
            CHECK(!err.isEmpty());
        }

        // Temperature out of range.
        {
            QJsonObject bad = obj;
            QJsonArray temps = bad.value("temps").toArray();
            temps[0] = 20;
            bad.insert("temps", temps);
            err.clear();
            FanCurve c = FanCurve::fromJson(bad, &err);
            CHECK(!c.isValid());
            CHECK(!err.isEmpty());
        }

        // Speed out of range.
        {
            QJsonObject bad = obj;
            QJsonArray speeds = bad.value("speeds").toArray();
            speeds[3] = 101;
            bad.insert("speeds", speeds);
            err.clear();
            FanCurve c = FanCurve::fromJson(bad, &err);
            CHECK(!c.isValid());
            CHECK(!err.isEmpty());
        }
    }

    // ---- Compact format ----
    {
        QString err;
        const QString spec = QStringLiteral("55,64,70,76,82,88;45,50,60,75,75,75,75");
        FanCurve curve = FanCurve::fromCompact(spec, &err);
        CHECK(err.isEmpty());
        CHECK(curve.isValid());
        CHECK(sameVectors(curve.temps, QVector<int>{55, 64, 70, 76, 82, 88}));
        CHECK(sameVectors(curve.speeds, QVector<int>{45, 50, 60, 75, 75, 75, 75}));

        // Tolerate whitespace around tokens.
        FanCurve spaced = FanCurve::fromCompact(
            QStringLiteral(" 55, 64, 70, 76, 82, 88 ; 45, 50, 60, 75, 75, 75, 75 "), &err);
        CHECK(err.isEmpty());
        CHECK(sameVectors(spaced.temps, curve.temps));
        CHECK(sameVectors(spaced.speeds, curve.speeds));

        // JSON round trip of compact-parsed curve.
        FanCurve fromJson = FanCurve::fromJson(curve.toJson(), &err);
        CHECK(err.isEmpty());
        CHECK(sameVectors(fromJson.temps, curve.temps));
        CHECK(sameVectors(fromJson.speeds, curve.speeds));
    }

    // ---- Invalid compact input rejection ----
    {
        const QStringList badSpecs = {
            QStringLiteral(""),
            QStringLiteral("55,64,70,76,82,88"),                        // missing speeds
            QStringLiteral("55,64,70,76,82,88;"),                       // empty speeds
            QStringLiteral("55,64,70,76,82;45,50,60,75,75,75,75"),      // 5 temps
            QStringLiteral("55,64,70,76,82,88;45,50,60,75,75,75"),      // 6 speeds
            QStringLiteral("55,64,70,76,82,88;45,50,60,75,75,75,75,75"), // 8 speeds
            QStringLiteral("55,64,70,76,82,88;45,50,60,75,75,75"),      // wrong
            QStringLiteral("a,b,c,d,e,f;45,50,60,75,75,75,75"),         // non-numeric temps
            QStringLiteral("55,64,70,76,82,88;45,50,60,75,75,75,x"),    // non-numeric speeds
            QStringLiteral("55,64,70,76,82,88;45,50,60,75,75,75,101"),  // speed too high
            QStringLiteral("55,64,70,76,82,88;45,50,60,75,75,75,-1"),   // speed negative
            QStringLiteral("55,64,70,76,82,82;45,50,60,75,75,75,75"),   // temps not strict
            QStringLiteral("29,64,70,76,82,88;45,50,60,75,75,75,75"),   // temp too low
            QStringLiteral("55,64,70,76,82,101;45,50,60,75,75,75,75"),  // temp too high
            QStringLiteral("55,64,70,76,82,88;45,50,60,75,75,75,75;1"), // extra section
        };
        for (const QString &spec : badSpecs) {
            QString err = QStringLiteral("stale");
            FanCurve c = FanCurve::fromCompact(spec, &err);
            CHECK(!c.isValid());
            CHECK(!err.isEmpty());
            CHECK(c.temps.isEmpty());
            CHECK(c.speeds.isEmpty());
        }
    }

    // ---- Presets ----
    {
        const QStringList names = {QStringLiteral("silent"), QStringLiteral("balanced"),
                                   QStringLiteral("performance"), QStringLiteral("max"),
                                   QStringLiteral("Silent"), QStringLiteral("BALANCED"),
                                   QStringLiteral("Performance"), QStringLiteral("MAX")};

        for (const QString &name : names) {
            for (bool isCpu : {true, false}) {
                FanCurve c = FanCurve::preset(name, isCpu);
                CHECK(c.isValid());
                CHECK(c.temps.size() == 6);
                CHECK(c.speeds.size() == 7);
                for (int i = 0; i < c.temps.size(); ++i) {
                    CHECK(c.temps[i] >= 30 && c.temps[i] <= 100);
                    if (i > 0)
                        CHECK(c.temps[i] > c.temps[i - 1]);
                }
                for (int s : c.speeds)
                    CHECK(s >= 0 && s <= 100);
                if (isCpu)
                    CHECK(c.speeds[6] >= 50);
            }
        }

        // max is full speed everywhere.
        for (bool isCpu : {true, false}) {
            FanCurve c = FanCurve::preset(QStringLiteral("max"), isCpu);
            for (int s : c.speeds)
                CHECK(s == 100);
        }

        // silent: CPU floor 25, GPU floor 0.
        {
            FanCurve cpu = FanCurve::preset(QStringLiteral("silent"), true);
            CHECK(cpu.isValid());
            int cpuMin = 1000;
            for (int s : cpu.speeds)
                cpuMin = qMin(cpuMin, s);
            CHECK(cpuMin == 25);
            CHECK(cpu.speeds[6] >= 50);

            FanCurve gpu = FanCurve::preset(QStringLiteral("silent"), false);
            CHECK(gpu.isValid());
            int gpuMin = 1000;
            for (int s : gpu.speeds)
                gpuMin = qMin(gpuMin, s);
            CHECK(gpuMin == 0);
        }

        // balanced / performance are non-decreasing and end higher than they start.
        for (const QString &name :
             {QStringLiteral("balanced"), QStringLiteral("performance")}) {
            for (bool isCpu : {true, false}) {
                FanCurve c = FanCurve::preset(name, isCpu);
                CHECK(c.isValid());
                for (int i = 1; i < c.speeds.size(); ++i)
                    CHECK(c.speeds[i] >= c.speeds[i - 1]);
                CHECK(c.speeds[6] > c.speeds[0]);
            }
        }

        // Unknown or empty preset is invalid.
        for (const QString &name : {QStringLiteral(""), QStringLiteral("unknown"),
                                    QStringLiteral("turbo"), QStringLiteral("silent2")}) {
            FanCurve c = FanCurve::preset(name, true);
            CHECK(!c.isValid());
            CHECK(c.temps.isEmpty());
            CHECK(c.speeds.isEmpty());
        }
    }

    // ---- Mode string conversions ----
    {
        CHECK(fanModeToString(FanMode::Auto) == QStringLiteral("auto"));
        CHECK(fanModeToString(FanMode::Silent) == QStringLiteral("silent"));
        CHECK(fanModeToString(FanMode::Advanced) == QStringLiteral("advanced"));
        CHECK(fanModeToString(FanMode::Unknown) == QStringLiteral("unknown"));

        CHECK(fanModeFromString(QStringLiteral("auto")) == FanMode::Auto);
        CHECK(fanModeFromString(QStringLiteral("silent")) == FanMode::Silent);
        CHECK(fanModeFromString(QStringLiteral("advanced")) == FanMode::Advanced);
        CHECK(fanModeFromString(QStringLiteral("AUTO")) == FanMode::Auto);
        CHECK(fanModeFromString(QStringLiteral(" Silent ")) == FanMode::Silent);
        CHECK(fanModeFromString(QStringLiteral("unknown")) == FanMode::Unknown);
        CHECK(fanModeFromString(QStringLiteral("bogus")) == FanMode::Unknown);
        CHECK(fanModeFromString(QString()) == FanMode::Unknown);

        for (FanMode m : {FanMode::Auto, FanMode::Silent, FanMode::Advanced, FanMode::Unknown})
            CHECK(fanModeFromString(fanModeToString(m)) == m);

        CHECK(shiftModeToString(ShiftMode::Eco) == QStringLiteral("eco"));
        CHECK(shiftModeToString(ShiftMode::Comfort) == QStringLiteral("comfort"));
        CHECK(shiftModeToString(ShiftMode::Sport) == QStringLiteral("sport"));
        CHECK(shiftModeToString(ShiftMode::Turbo) == QStringLiteral("turbo"));
        CHECK(shiftModeToString(ShiftMode::Unspecified) == QStringLiteral("unspecified"));
        CHECK(shiftModeToString(ShiftMode::Unknown) == QStringLiteral("unknown"));

        CHECK(shiftModeFromString(QStringLiteral("eco")) == ShiftMode::Eco);
        CHECK(shiftModeFromString(QStringLiteral("comfort")) == ShiftMode::Comfort);
        CHECK(shiftModeFromString(QStringLiteral("sport")) == ShiftMode::Sport);
        CHECK(shiftModeFromString(QStringLiteral("turbo")) == ShiftMode::Turbo);
        CHECK(shiftModeFromString(QStringLiteral("ECO")) == ShiftMode::Eco);
        CHECK(shiftModeFromString(QStringLiteral(" Comfort ")) == ShiftMode::Comfort);
        CHECK(shiftModeFromString(QStringLiteral("unspecified")) == ShiftMode::Unspecified);
        CHECK(shiftModeFromString(QStringLiteral("unknown")) == ShiftMode::Unknown);
        CHECK(shiftModeFromString(QStringLiteral("bogus")) == ShiftMode::Unknown);

        for (ShiftMode m : {ShiftMode::Eco, ShiftMode::Comfort, ShiftMode::Sport,
                            ShiftMode::Turbo, ShiftMode::Unspecified, ShiftMode::Unknown})
            CHECK(shiftModeFromString(shiftModeToString(m)) == m);
    }

    // ---- FanStatus::toJson ----
    {
        FanStatus st;
        st.firmware = QStringLiteral("16Q2EMS1.107");
        st.cpuTemp = 55;
        st.gpuTemp = 48;
        st.cpuRpm = 3200;
        st.gpuRpm = 2800;
        st.fanModeRaw = 0x0D;
        st.fanMode = FanMode::Auto;
        st.availableFanModes = QStringList{QStringLiteral("auto"), QStringLiteral("silent"),
                                           QStringLiteral("advanced")};
        st.shiftModeRaw = 0xC0;
        st.shiftMode = ShiftMode::Sport;
        st.coolerBoost = true;
        st.cpuCurve = validCpuCurve();
        st.gpuCurve = validGpuCurve();

        const QJsonObject j = st.toJson();
        CHECK(j.value("firmware").toString() == QStringLiteral("16Q2EMS1.107"));

        const QJsonObject cpu = j.value("cpu").toObject();
        CHECK(cpu.value("temp").toInt() == 55);
        CHECK(cpu.value("rpm").toInt() == 3200);

        const QJsonObject gpu = j.value("gpu").toObject();
        CHECK(gpu.value("temp").toInt() == 48);
        CHECK(gpu.value("rpm").toInt() == 2800);

        CHECK(j.value("fan_mode").toString() == QStringLiteral("auto"));
        CHECK(j.value("fan_mode_raw").toInt() == 0x0D);

        const QJsonArray modes = j.value("available_fan_modes").toArray();
        CHECK(modes.size() == 3);
        CHECK(modes.at(0).toString() == QStringLiteral("auto"));
        CHECK(modes.at(1).toString() == QStringLiteral("silent"));
        CHECK(modes.at(2).toString() == QStringLiteral("advanced"));

        CHECK(j.value("shift_mode").toString() == QStringLiteral("sport"));
        CHECK(j.value("shift_mode_raw").toInt() == 0xC0);
        CHECK(j.value("cooler_boost").toBool() == true);

        const QJsonObject curves = j.value("curves").toObject();
        const QJsonObject cpuCurve = curves.value("cpu").toObject();
        CHECK(cpuCurve.value("temps").toArray().size() == 6);
        CHECK(cpuCurve.value("speeds").toArray().size() == 7);
        CHECK(cpuCurve.value("temps").toArray().at(0).toInt() == 40);
        CHECK(cpuCurve.value("speeds").toArray().at(6).toInt() == 100);
        const QJsonObject gpuCurve = curves.value("gpu").toObject();
        CHECK(gpuCurve.value("temps").toArray().size() == 6);
        CHECK(gpuCurve.value("speeds").toArray().size() == 7);
        CHECK(gpuCurve.value("temps").toArray().at(0).toInt() == 45);

        // Unknown/unspecified rendering.
        FanStatus unknown;
        unknown.fanMode = FanMode::Unknown;
        unknown.shiftMode = ShiftMode::Unspecified;
        unknown.availableFanModes = st.availableFanModes;
        const QJsonObject uj = unknown.toJson();
        CHECK(uj.value("fan_mode").toString() == QStringLiteral("unknown"));
        CHECK(uj.value("fan_mode_raw").toInt() == -1);
        CHECK(uj.value("shift_mode").toString() == QStringLiteral("unspecified"));
        CHECK(uj.value("shift_mode_raw").toInt() == -1);
        CHECK(uj.value("cooler_boost").toBool() == false);
    }

    // ---- validateCurve rules ----
    {
        FanController controller;
        QString err;

        const FanCurve cpu = validCpuCurve();
        const FanCurve gpu = validGpuCurve();

        err = QStringLiteral("stale");
        CHECK(controller.validateCurve(cpu, true, &err));
        CHECK(err.isEmpty());
        CHECK(controller.lastError().isEmpty());

        err = QStringLiteral("stale");
        CHECK(controller.validateCurve(gpu, false, &err));
        CHECK(err.isEmpty());

        auto expectInvalid = [&](const FanCurve &curve, bool isCpu, const char *label) {
            QString e = QStringLiteral("stale");
            const bool ok = controller.validateCurve(curve, isCpu, &e);
            if (ok) {
                std::fprintf(stderr, "expected invalid curve: %s\n", label);
                return false;
            }
            if (e.isEmpty() || e != controller.lastError()) {
                std::fprintf(stderr, "error/m_lastError not synced: %s\n", label);
                return false;
            }
            return true;
        };

        // Structure: temperature count.
        {
            FanCurve c = cpu;
            c.temps.removeLast();
            CHECK(expectInvalid(c, true, "cpu 5 temps"));
        }
        {
            FanCurve c = cpu;
            c.temps.append(95);
            CHECK(expectInvalid(c, true, "cpu 7 temps"));
        }
        {
            FanCurve c = gpu;
            c.temps.removeLast();
            CHECK(expectInvalid(c, false, "gpu 5 temps"));
        }

        // Structure: speed count.
        {
            FanCurve c = cpu;
            c.speeds.removeLast();
            CHECK(expectInvalid(c, true, "cpu 6 speeds"));
        }
        {
            FanCurve c = gpu;
            c.speeds.append(100);
            CHECK(expectInvalid(c, false, "gpu 8 speeds"));
        }

        // Temperature range.
        {
            FanCurve c = cpu;
            c.temps[0] = 29;
            CHECK(expectInvalid(c, true, "temp below 30"));
        }
        {
            FanCurve c = cpu;
            c.temps[5] = 101;
            CHECK(expectInvalid(c, true, "temp above 100"));
        }

        // Temperature strict increase.
        {
            FanCurve c = cpu;
            c.temps[2] = c.temps[1];
            CHECK(expectInvalid(c, true, "equal temps"));
        }
        {
            FanCurve c = gpu;
            c.temps[3] = c.temps[2] - 1;
            CHECK(expectInvalid(c, false, "decreasing temps"));
        }

        // Speed range.
        {
            FanCurve c = cpu;
            c.speeds[0] = -1;
            CHECK(expectInvalid(c, true, "speed below 0"));
        }
        {
            FanCurve c = cpu;
            c.speeds[3] = 101;
            CHECK(expectInvalid(c, true, "speed above 100"));
        }
        {
            FanCurve c = gpu;
            c.speeds[2] = -5;
            CHECK(expectInvalid(c, false, "gpu speed below 0"));
        }

        // CPU safety: all zero rejected, top speed >= 30.
        {
            FanCurve c = cpu;
            c.speeds = QVector<int>(7, 0);
            CHECK(expectInvalid(c, true, "cpu all zero"));
        }
        {
            FanCurve c = cpu;
            c.speeds = QVector<int>{30, 30, 30, 30, 30, 30, 29};
            CHECK(expectInvalid(c, true, "cpu top speed 29"));
        }
        {
            FanCurve c = cpu;
            c.speeds = QVector<int>{30, 30, 30, 30, 30, 30, 30};
            err.clear();
            CHECK(controller.validateCurve(c, true, &err));
            CHECK(err.isEmpty());
        }

        // GPU safety: low speeds may be 0, top speed >= 20.
        {
            FanCurve c = gpu;
            c.speeds = QVector<int>{0, 0, 0, 0, 0, 0, 19};
            CHECK(expectInvalid(c, false, "gpu top speed 19"));
        }
        {
            FanCurve c = gpu;
            c.speeds = QVector<int>{0, 0, 0, 0, 0, 0, 20};
            err.clear();
            CHECK(controller.validateCurve(c, false, &err));
            CHECK(err.isEmpty());
        }
        {
            FanCurve c = gpu;
            c.speeds = QVector<int>(7, 0);
            CHECK(expectInvalid(c, false, "gpu all zero"));
        }

        // Null error pointer must not crash.
        {
            FanCurve c = cpu;
            c.temps[0] = 10;
            CHECK(!controller.validateCurve(c, true));
            CHECK(!controller.lastError().isEmpty());
        }
    }

    std::printf("test_fan: all checks passed\n");
    return 0;
}
