"""USB supply and battery charging are independent states."""

from homeassistant.components.binary_sensor import (
    BinarySensorDeviceClass,
    BinarySensorEntity,
    BinarySensorEntityDescription,
)
from homeassistant.config_entries import ConfigEntry
from homeassistant.const import EntityCategory
from homeassistant.core import HomeAssistant
from homeassistant.helpers.entity_platform import AddConfigEntryEntitiesCallback

from .coordinator import InkCoordinator
from .entity import InkEntity

POWER = (
    BinarySensorEntityDescription(
        key="usb", translation_key="usb",
        device_class=BinarySensorDeviceClass.PLUG,
        entity_category=EntityCategory.DIAGNOSTIC,
    ),
    BinarySensorEntityDescription(
        key="charging", translation_key="charging",
        device_class=BinarySensorDeviceClass.BATTERY_CHARGING,
        entity_category=EntityCategory.DIAGNOSTIC,
    ),
)


async def async_setup_entry(
    hass: HomeAssistant,
    entry: ConfigEntry[InkCoordinator],
    async_add_entities: AddConfigEntryEntitiesCallback,
) -> None:
    async_add_entities(PowerSensor(entry, description) for description in POWER)


class PowerSensor(InkEntity, BinarySensorEntity):
    """One indicator from the card power pins."""

    @property
    def is_on(self) -> bool | None:
        return self.coordinator.data.get(self.entity_description.key)
