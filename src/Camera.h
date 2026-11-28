#pragma once

#include <glm/glm.hpp>
#include <glm/gtc/matrix_transform.hpp>

#include <algorithm>
#include <cmath>

// Free-look (fly) camera. Yaw/pitch in degrees, yaw = -90 looks down -Z.
struct Camera {
    glm::vec3 pos{0.0f, 9.0f, 30.0f};
    float yaw   = -90.0f;
    float pitch = -6.0f;
    float fov   = 60.0f;
    float speed = 18.0f;      // metres per second
    float nearPlane = 0.2f;
    float farPlane  = 30000.0f;

    glm::vec3 forward() const
    {
        float cy = std::cos(glm::radians(yaw)), sy = std::sin(glm::radians(yaw));
        float cp = std::cos(glm::radians(pitch)), sp = std::sin(glm::radians(pitch));
        return glm::normalize(glm::vec3(cy * cp, sp, sy * cp));
    }

    glm::vec3 right() const
    {
        return glm::normalize(glm::cross(forward(), glm::vec3(0, 1, 0)));
    }

    glm::mat4 view() const
    {
        return glm::lookAt(pos, pos + forward(), glm::vec3(0, 1, 0));
    }

    glm::mat4 projection(float aspect) const
    {
        return glm::perspective(glm::radians(fov), aspect, nearPlane, farPlane);
    }

    void rotate(float dxPixels, float dyPixels, float sensitivity = 0.12f)
    {
        yaw += dxPixels * sensitivity;
        pitch -= dyPixels * sensitivity;
        pitch = std::clamp(pitch, -89.0f, 89.0f);
        if (yaw > 360.0f) yaw -= 360.0f;
        if (yaw < -360.0f) yaw += 360.0f;
    }
};
