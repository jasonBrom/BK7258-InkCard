"""InkCard environmental sensor integration."""

from homeassistant.config_entries import ConfigEntry
from homeassistant.const import Platform
from homeassistant.core import HomeAssistant

from .coordinator import InkCoordinator

PLATFORMS = [Platform.SENSOR, Platform.BINARY_SENSOR]


async def async_setup_entry(hass: HomeAssistant, entry: ConfigEntry[InkCoordinator]) -> bool:
    """Subscribe before adding platforms so the first report is retained."""
    entry.runtime_data = InkCoordinator(hass, entry)
    await hass.config_entries.async_forward_entry_setups(entry, PLATFORMS)
    return True


async def async_unload_entry(hass: HomeAssistant, entry: ConfigEntry[InkCoordinator]) -> bool:
    """The entry unload callback also detaches the receiver and timer."""
    return await hass.config_entries.async_unload_platforms(entry, PLATFORMS)
