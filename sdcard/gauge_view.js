// The pressure gauge (uses the Gauge.js library in gauge.min.js).
const gaugeView = (() => {
  let gauge = null;

  function create(canvas) {
    const options = {
      angle: -0.39,
      lineWidth: 0.1,
      radiusScale: 1,
      pointer: { length: 0.5, strokeWidth: 0.04, color: '#999999' },
      limitMax: true,
      limitMin: false,
      colorStart: '#6FADCF',
      colorStop: '#8FC0DA',
      strokeColor: '#E0E0E0',
      highDpiSupport: true,
      staticLabels: { font: '15px sans-serif', labels: [0, 1, 2, 3, 4, 5, 6, 7, 8, 9, 10, 11, 12], color: '#999999', fractionDigits: 0 },
      staticZones: [
        { strokeStyle: themeVar('--gauge-low', '#3c3c3c'), min: 0, max: 3 },
        { strokeStyle: themeVar('--gauge-mid', '#a07820'), min: 3, max: 7 },
        { strokeStyle: themeVar('--gauge-high', '#f0c040'), min: 7, max: 10 },
        { strokeStyle: themeVar('--gauge-danger', '#5e0000'), min: 10, max: 12 },
      ],
    };
    gauge = new Gauge(canvas).setOptions(options);
    gauge.maxValue = 12;
    gauge.setMinValue(0);
    gauge.animationSpeed = 32;
    gauge.set(0);
  }

  function set(bar) { if (gauge) gauge.set(parseFloat(bar)); }

  return { create, set };
})();
