package com.esp;

// ESP Configuration by @VDYYDV
public class EspConfig implements java.io.Serializable {

    private static final long serialVersionUID = 2L;

    public boolean espEnabled = false;
    public boolean boxEnabled = true;
    public boolean lineEnabled = true;
    public boolean namesEnabled = true;
    public boolean distanceEnabled = true;
    public boolean healthEnabled = true;
    public boolean counterEnabled = true;
    public boolean fovCircleEnabled = false;
    public boolean aimbotEnabled = false;

    public float maxEspDistance = 250.0f;
    public float maxAimbotDistance = 100.0f;
    public float fovSize = 150.0f;
    public float aimbotSmooth = 5.0f;
    public float aimbotOffsetY = 0.0f;

    public int colorBox = 0xFFFF0000;
    public int colorLine = 0xFF00FF00;
    public int colorText = 0xFFFFFFFF;
    public int colorFov = 0x80FFFFFF;
    public int colorHealthFull = 0xFF00FF00;
    public int colorHealthLow = 0xFFFF0000;

    public float lineWidth = 2.0f;
    public float boxWidth = 3.0f;
    public float textSize = 24.0f;

    private String gamePackage = "com.catsbit.oxidesurvivalisland";

    public String getGamePackage() {
        return gamePackage;
    }

    public int getHealthColor(float healthPercent) {
        if (healthPercent > 50) return colorHealthFull;
        if (healthPercent > 25) return 0xFFFFFF00;
        return colorHealthLow;
    }

    public void reset() {
        espEnabled = false;
        boxEnabled = true;
        lineEnabled = true;
        namesEnabled = true;
        distanceEnabled = true;
        healthEnabled = true;
        counterEnabled = true;
        fovCircleEnabled = false;
        aimbotEnabled = false;

        maxEspDistance = 250.0f;
        maxAimbotDistance = 100.0f;
        fovSize = 150.0f;
        aimbotSmooth = 5.0f;
        aimbotOffsetY = 0.0f;

        colorBox = 0xFFFF0000;
        colorLine = 0xFF00FF00;
        colorText = 0xFFFFFFFF;
        colorFov = 0x80FFFFFF;
        colorHealthFull = 0xFF00FF00;
        colorHealthLow = 0xFFFF0000;

        lineWidth = 2.0f;
        boxWidth = 3.0f;
        textSize = 24.0f;
    }

    @Override
    public String toString() {
        return String.format(
            "EspConfig:\n" +
            "  ESP: %s\n" +
            "  Box: %s, Line: %s, Names: %s, Distance: %s\n" +
            "  Max Distance: %.0fm\n" +
            "  Game: %s",
            espEnabled ? "ON" : "OFF",
            boxEnabled ? "ON" : "OFF",
            lineEnabled ? "ON" : "OFF",
            namesEnabled ? "ON" : "OFF",
            distanceEnabled ? "ON" : "OFF",
            maxEspDistance,
            getGamePackage()
        );
    }
}
