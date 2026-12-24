"""InkCard measurements and calibration quality."""

from homeassistant.components.sensor import (
    SensorDeviceClass,
    SensorEntity,
    SensorEntityDescription,
    SensorStateClass,
)
from homeassistant.config_entries import ConfigEntry
from homeassistant.const import (
    PERCENTAGE,
    EntityCategory,
    UnitOfElectricPotential,
    UnitOfLength,
    UnitOfPressure,
    UnitOfTemperature,
)
from homeassistant.core import HomeAssistant
from homeassistant.helpers.entity_platform import AddConfigEntryEntitiesCallback

from .coordinator import InkCoordinator
from .entity import InkEntity

MEASUREMENT = SensorStateClass.MEASUREMENT
SENSORS = (
    SensorEntityDescription(
        key="temperature", translation_key="temperature",
        device_class=SensorDeviceClass.TEMPERATURE,
        native_unit_of_measurement=UnitOfTemperature.CELSIUS,
        state_class=MEASUREMENT, suggested_display_precision=1,
    ),
    SensorEntityDescription(
        key="humidity", translation_key="humidity",
        device_class=SensorDeviceClass.HUMIDITY,
        native_unit_of_measurement=PERCENTAGE,
        state_class=MEASUREMENT, suggested_display_precision=1,
    ),
    SensorEntityDescription(
        key="pressure", translation_key="pressure",
        device_class=SensorDeviceClass.ATMOSPHERIC_PRESSURE,
        native_unit_of_measurement=UnitOfPressure.HPA,
        state_class=MEASUREMENT, suggested_display_precision=1,
    ),
    SensorEntityDescription(
        key="voltage", translation_key="voltage",
        device_class=SensorDeviceClass.VOLTAGE,
        native_unit_of_measurement=UnitOfElectricPotential.VOLT,
        state_class=MEASUREMENT, suggested_display_precision=2,
    ),
    SensorEntityDescription(
        key="altitude", translation_key="altitude", icon="mdi:elevation-rise",
        native_unit_of_measurement=UnitOfLength.METERS,
        state_class=MEASUREMENT, suggested_display_precision=1,
    ),
    SensorEntityDescription(
        key="resistance", translation_key="resistance", icon="mdi:resistor",
        native_unit_of_measurement="kΩ", state_class=MEASUREMENT,
        suggested_display_precision=2,
    ),
    # Keep Bosch's indoor index and estimated concentrations distinct from
    # HA's outdoor AQI, direct CO2 measurements and mass concentration.
    SensorEntityDescription(
        key="iaq", translation_key="iaq", icon="mdi:air-filter",
        state_class=MEASUREMENT, suggested_display_precision=1,
    ),
    SensorEntityDescription(
        key="tvoc", translation_key="tvoc", icon="mdi:molecule",
        native_unit_of_measurement="ppb", state_class=MEASUREMENT,
    ),
    SensorEntityDescription(
        key="eco2", translation_key="eco2", icon="mdi:molecule-co2",
        native_unit_of_measurement="ppm", state_class=MEASUREMENT,
    ),
    SensorEntityDescription(
        key="accuracy", translation_key="accuracy", icon="mdi:signal",
        entity_category=EntityCategory.DIAGNOSTIC,
    ),
)


async def async_setup_entry(
    hass: HomeAssistant,
    entry: ConfigEntry[InkCoordinator],
    async_add_entities: AddConfigEntryEntitiesCallback,
) -> None:
    """Keep all entities registered even during BSEC warmup."""
    async_add_entities(InkSensor(entry, description) for description in SENSORS)


class InkSensor(InkEntity, SensorEntity):
    """One measured or derived value."""

    @property
    def native_value(self) -> int | float | None:
        return self.coordinator.data.get(self.entity_description.key)
