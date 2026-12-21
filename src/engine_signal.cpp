// SPDX-License-Identifier: GPL-2.0-or-later
// Copyright (C) 2026 Juerg Kuenzi

#include "engine_signal.h"

bool DecodeN2kPayload(const std::vector<uint8_t>& v, N2kMessage& out) {
  // Typ, Länge, Priorität, PGN (3), Ziel
  if (v.size() < 8) return false;
  size_t i = 3;
  out.pgn = v[i] | (static_cast<uint32_t>(v[i + 1]) << 8) | (static_cast<uint32_t>(v[i + 2]) << 16);
  i += 3;
  i++;  // Ziel
  if (v[0] == 0x93) {
    if (v.size() < i + 6) return false;
    out.source = v[i++];
    i += 4;  // Zeit
  } else {
    out.source = 255;
  }
  if (i >= v.size()) return false;
  out.length = v[i++];
  if (out.length > v.size() - i) return false;
  out.data = v.data() + i;
  return true;
}

bool DecodeSwitchBank(const uint8_t* data, size_t len, uint8_t bank, uint8_t channel,
                      uint8_t& value) {
  if (channel < 1 || channel > 28) return false;
  const size_t byte = 1 + (channel - 1) / 4;
  if (!data || len <= byte || data[0] != bank) return false;
  value = (data[byte] >> (((channel - 1) % 4) * 2)) & 3;
  return true;
}

void EngineSignal::OnValue(uint8_t value, uint32_t nowMs) {
  m_has = true;
  m_value = value & 3;
  m_at = nowMs;
}

EngineReason EngineSignal::Reason(uint32_t nowMs) const {
  if (!m_has) return EngineReason::NoMessage;
  if (nowMs - m_at >= kStaleMs) return EngineReason::Stale;
  if (m_value == 2) return EngineReason::CerboError;
  if (m_value == 3) return EngineReason::CerboUnavailable;
  return EngineReason::Ok;
}

EngineState EngineSignal::State(uint32_t nowMs) const {
  if (Reason(nowMs) != EngineReason::Ok) return EngineState::Unknown;
  return m_value == 1 ? EngineState::Running : EngineState::Off;
}

void EngineGate::SetEnabled(bool enabled, uint32_t nowMs) {
  if (enabled && !m_enabled) {
    m_enabledAt = nowMs;
    m_everKnown = false;
  }
  m_enabled = enabled;
}

bool EngineGate::InStartupHold(uint32_t nowMs) const {
  return m_enabled && !m_everKnown && m_state == EngineState::Unknown &&
         nowMs - m_enabledAt < kStartupHoldMs;
}

void EngineGate::OnState(EngineState s, uint32_t nowMs) {
  if (s != EngineState::Unknown) m_everKnown = true;
  if (s == EngineState::Running && m_state == EngineState::Off) {
    // Start erkannt: Schonfrist ab der aktuellen Temperatur
    m_grace = true;
    m_startAt = nowMs;
    m_startKnown = m_hasLast;
    m_startCelsius = m_lastCelsius;
  }
  if (s != EngineState::Running) m_grace = false;
  m_state = s;
}

void EngineGate::OnReading(double celsius) {
  m_lastCelsius = celsius;
  m_hasLast = true;
  if (m_grace && !m_startKnown) {
    m_startKnown = true;
    m_startCelsius = celsius;
  }
}

bool EngineGate::InGrace(uint32_t nowMs) const {
  return m_state == EngineState::Running && m_grace && nowMs - m_startAt < kGraceMs;
}

bool EngineGate::MonitorAllowed(double celsius, uint32_t nowMs) const {
  switch (m_state) {
    case EngineState::Unknown:
      return !InStartupHold(nowMs);
    case EngineState::Off:
      return false;
    case EngineState::Running:
      if (InGrace(nowMs)) return m_startKnown && celsius > m_startCelsius + kGraceRise;
      return true;
  }
  return true;
}
