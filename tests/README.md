# Pruebas de Componentes

Sketches independientes para probar y calibrar cada componente por separado antes de usar el firmware principal (`src/main.cpp`).

## 1. Prueba y Calibración del Sensor UV (`tests/calibracion_uv`)

Permite ver en tiempo real el valor crudo del ADC (`0–4095`), voltaje en `mV`, ruido entre muestras, índice UV estimado y el porcentaje de persiana equivalente sin mover el motor.

### Compilar, subir y abrir monitor serie
```powershell
pio run -e esp32_test_uv -t upload
pio device monitor
```

### Procedimiento de calibración
1. **Oscuridad (offset base):** Tapa completamente el sensor (sin luz) y escribe `DARK` en el monitor serie.
2. **Referencia UV (escala):** Expón el sensor a luz solar directa (o una fuente UV conocida), consulta el índice UV local en tu zona y escribe `REF <valor>` (por ejemplo, `REF 6.0`).
3. **Ver resultados:** Escribe `STATS` para ver el rango medido y las constantes sugeridas (`UV_OFFSET_MV` y `UV_SCALE_FACTOR`).

### Comandos disponibles (`115200` baudios)
- `DARK` (o `CERO`) — Mide y aplica el offset en oscuridad.
- `REF <uv>` — Calcula el factor de escala usando un índice UV real.
- `STATS` — Muestra el resumen de la sesión y las constantes de calibración.
- `CSV` — Alterna salida en formato CSV (útil para copiar a Excel o graficar).
- `PAUSA` — Pausa o reanuda la impresión continua.
- `RESET` — Restaura calibración (`offset = 0`, `escala = 1.0`) y borra estadísticas.
- `HELP` — Muestra la ayuda.
