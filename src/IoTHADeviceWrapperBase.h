
/*
  IoTHADeviceWrapperBase.h - Abstract class for Home Assistant device.
  Copyright (c) 2024 Peter Kaleja.  All right reserved.

  This library is free software; you can redistribute it and/or
  modify it under the terms of the GNU Lesser General Public
  License as published by the Free Software Foundation; either
  version 2.1 of the License, or (at your option) any later version.

  This library is distributed in the hope that it will be useful,
  but WITHOUT ANY WARRANTY; without even the implied warranty of
  MERCHANTABILITY or FITNESS FOR A PARTICULAR PURPOSE.  See the GNU
  Lesser General Public License for more details.

  You should have received a copy of the GNU Lesser General Public
  License along with this library; if not, write to the Free Software
  Foundation, Inc., 51 Franklin St, Fifth Floor, Boston, MA  02110-1301  USA
*/

#ifndef IOTHADEVICEWRAPPERBASE_H
#define IOTHADEVICEWRAPPERBASE_H

#include <ArduinoHA.h>
#include <string.h>

// Forward declarations — allow IoTDevice friend and accept() signature without full includes.
class IoTDevice;
class IoTHADeviceVisitor;

/**
 * @class IoTHADeviceWrapperBase
 * @brief Abstract base class for Home Assistant device wrappers.
 *
 * This class defines a common interface for device wrappers that integrate with Home Assistant (HA).
 * It enforces the implementation of a method to publish the device's value or state to HA.
 *
 * All derived classes must implement the publishValue() method, which is intended to send the current
 * value or state of the device to Home Assistant, optionally forcing the update even if the value has not changed.
 */
class IoTHADeviceWrapperBase
{
    friend class IoTDevice;

public:
    /**
     * @brief Default constructor — for composite wrappers that have no unique ID of their own.
     */
    IoTHADeviceWrapperBase() = default;

    /**
     * @brief Construct with a unique ID suffix.
     *
     * Copies uniqueIdSuffix into an internal buffer.  Derived leaf wrappers
     * (IoTHASensorNumberWrapper, IoTHASwitchWrapper) pass this buffer — which is
     * populated here, before any member is initialised — to their underlying
     * HA entity.  This guarantees the pointer stored by the HA entity remains valid
     * for the lifetime of the wrapper.
     *
     * @param uniqueIdSuffix  Sensor/switch type identifier, unique within the device
     *                        (e.g. "wifi_rssi", "relay_heat").  A device-unique prefix
     *                        is prepended later via setUniqueIdPrefix().
     */
    explicit IoTHADeviceWrapperBase(const char* uniqueIdSuffix)
    {
        strncpy(_uniqueIdBuf, uniqueIdSuffix, sizeof(_uniqueIdBuf) - 1);
        _uniqueIdBuf[sizeof(_uniqueIdBuf) - 1] = '\0';
    }

    /**
     * @brief Prepend a device-unique prefix to the entity unique ID.
     *
     * Called by IoTDevice::setComponentsUniqueIdPrefix() after the device MAC is
     * known (inside IoTApplication::setupHA()), before MQTT connects and the
     * discovery message is sent.  Since the underlying HA entity stores a pointer
     * to _uniqueIdBuf, the discovery message automatically picks up the new value.
     *
     * Override in composite wrappers to propagate the prefix to child entities.
     *
     * @param prefix  Short device-unique string (e.g. 4-char MAC hash "3A7F").
     */
    virtual void setUniqueIdPrefix(const char* prefix)
    {
        // "%.4s_%.42s" caps prefix to 4 chars and suffix to 42 chars:
        // max output = 4 + 1 + 42 = 47 chars, which fits in _uniqueIdBuf[48] with null.
        char built[sizeof(_uniqueIdBuf)];
        snprintf(built, sizeof(built), "%.4s_%.42s", prefix, _uniqueIdBuf);
        memcpy(_uniqueIdBuf, built, sizeof(_uniqueIdBuf));
    }

    /**
     * @brief Virtual destructor.
     *
     * Ensures proper cleanup of derived classes.
     */
    virtual ~IoTHADeviceWrapperBase() = default;

    /**
     * @brief Returns the current full unique ID string (suffix or prefixed suffix).
     *
     * Valid after construction.  Reflects any prefix applied via setUniqueIdPrefix().
     */
    const char* uniqueIdBuf() const { return _uniqueIdBuf; }

    /**
     * @brief Publish the current value or state to Home Assistant.
     *
     * This pure virtual function must be implemented by all derived classes. It is responsible for
     * sending the current value or state of the device to Home Assistant.
     *
     * @param force If true, force publishing even if the value hasn't changed (default: false).
     * @return true if the value was published successfully, false otherwise.
     */
    virtual bool publishValue(const bool force = false) = 0;

    /**
     * @brief Read hardware and refresh internal state.
     *
     * Default is a no-op returning true. Override in concrete classes that need to
     * poll hardware (e.g. requestTemperatures() for DS18B20) before publishValue().
     *
     * @param force If true, force update even if state hasn't changed.
     * @return true on success, false on hardware error.
     */
    virtual bool update(bool force = false) { return true; }

    /**
     * @brief Return a JSON fragment describing current sensor state for the web UI.
     *
     * Returns the *inner content* of the component's array contribution: a
     * comma-separated sequence of {"key":value,...} objects WITHOUT surrounding [].
     * IoTDevice::allComponentsStatusJSON() wraps the combined result in one [...].
     *
     * Default returns an empty String (component contributes nothing to status).
     */
    virtual String statusJSON() const { return String(); }

    /**
     * @brief Handle a web-originated command (e.g. toggle from the browser UI).
     *
     * Implementations should check whether uid matches their own entity ID and,
     * if so, apply the requested state and return true.
     * The default no-op returns false (component ignored).
     */
    virtual bool handleWebCommand(const char* uid, bool state) { return false; }

    /**
     * @brief Accept a visitor (Visitor pattern).
     *
     * Concrete leaf components call visitor.Visit(this).
     * Composite components (e.g. IoTBME280Sensor) call visitor.Visit() on each
     * inner slot so the visitor sees individual entities, not the composite.
     *
     * @param visitor  Visitor to dispatch to.
     */
    virtual void accept(IoTHADeviceVisitor& visitor) = 0;

    /**
     * @brief Register all internal HA entities with the HAMqtt singleton.
     *
     * Called once from IoTApplication constructor body after _mqtt is constructed,
     * so HAMqtt::instance() is valid. Default is a no-op — override in every
     * leaf wrapper to call HAMqtt::instance()->addDeviceType(&entity).
     * Composite wrappers iterate their children.
     */
    virtual void registerWithMqtt() {}

protected:
    /**
     * @brief Persistent buffer holding the entity unique ID.
     *
     * Leaf wrappers (IoTHASensorNumberWrapper, IoTHASwitchWrapper) initialise their
     * HA entity with a pointer to this buffer.  Composite wrappers leave the buffer
     * zeroed and do not use it directly.  Sized to hold a 4-char MAC hash prefix + "_" +
     * a typical sensor suffix with room to spare.
     */
    char _uniqueIdBuf[48] = {};

    /**
     * @brief Initialise the device/sensor on application start-up.
     *
     * Called once by IoTDevice::preSetup() for every registered component.
     * Default is a no-op. Override in concrete classes that require hardware
     * initialisation (e.g. OneWire bus scan, sensor resolution setup).
     */
    virtual void begin() {}
};

#endif // IOTHADEVICEWRAPPERBASE_H
