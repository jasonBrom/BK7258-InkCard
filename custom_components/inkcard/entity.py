"""One physical card shared by the measurements and its power indicators."""

from homeassistant.config_entries import ConfigEntry
from homeassistant.helpers.device_registry import CONNECTION_BLUETOOTH, DeviceInfo
from homeassistant.helpers.entity import EntityDescription
from homeassistant.helpers.update_coordinator import CoordinatorEntity

from .const import DOMAIN
from .coordinator import InkCoordinator


class InkEntity(CoordinatorEntity[InkCoordinator]):
    """Keep IDs stable when the user changes the card name in Home Assistant."""

    _attr_has_entity_name = True

    def __init__(
        self, entry: ConfigEntry[InkCoordinator], description: EntityDescription
    ) -> None:
        super().__init__(entry.runtime_data)
        address = self.coordinator.address
        self.entity_description = description
        self._attr_unique_id = f"{address}_{description.key}"
        self._attr_device_info = DeviceInfo(
            identifiers={(DOMAIN, address)},
            connections=set() if self.coordinator.wifi else {(CONNECTION_BLUETOOTH, address)},
            name=entry.title,
            manufacturer="InkCard",
            model="BK7258 / BME690",
        )

    @property
    def available(self) -> bool:
        """Only this field goes unavailable if a page expires or its value is invalid."""
        return super().available and self.entity_description.key in self.coordinator.data
