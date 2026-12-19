// Kueri Flux Analitik Lanjut - Tugas Modul 8 (Bagian 8.7)
// Mengambil data suhu kritis (> 30.0 C) pada Zona-A dalam 15 menit terakhir

from(bucket: "telemetri-industri")
  |> range(start: -15m)
  |> filter(fn: (r) => r["_measurement"] == "monitoring_lingkungan")
  |> filter(fn: (r) => r["zona"] == "Zona-A")
  |> filter(fn: (r) => r["_field"] == "suhu")
  |> filter(fn: (r) => r._value > 30.0)
  |> yield(name: "suhu_kritis_zona_a")
