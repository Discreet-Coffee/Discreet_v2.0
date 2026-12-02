// The live graph (uses the Chart.js library in chart.js).
// Temperature is on the left axis, pressure on the right (0 to 12 bar), and weight
// on a hidden axis (0 to 50 g).
const chartView = (() => {
  const MAX_POINTS = 160;
  let chart = null;

  function line(label, colour, extra) {
    return Object.assign({ label, data: [], borderColor: colour, tension: 0.2, pointRadius: 0, pointStyle: 'line' }, extra || {});
  }

  function create(canvas) {
    const grid = themeVar('--chart-grid', 'rgba(240,192,64,0.08)');
    const text = themeVar('--chart-text', '#887060');
    chart = new Chart(canvas.getContext('2d'), {
      type: 'line',
      data: {
        labels: [],
        datasets: [
          line('Temp', themeVar('--chart-temp', '#00aeae')),
          line('Pressure', themeVar('--chart-pressure', '#f0c040'), { yAxisID: 'pressureAxis' }),
          line('Target', themeVar('--chart-target', '#a07820'), { borderDash: [5, 5] }),
          line('Weight', themeVar('--chart-weight', 'orange'), { yAxisID: 'weightAxis' }),
          line('Target weight', themeVar('--chart-targetweight', 'orange'), { borderDash: [5, 5], yAxisID: 'weightAxis' }),
        ],
      },
      options: {
        animation: false,
        responsive: true,
        scales: {
          x: { display: false, grid: { color: grid }, ticks: { color: text } },
          y: { type: 'linear', position: 'left', grid: { color: grid }, ticks: { color: text }, title: { display: true, text: 'Temp (C)', color: text } },
          pressureAxis: { type: 'linear', position: 'right', min: 0, max: 12, grid: { color: grid }, ticks: { color: text }, title: { display: true, text: 'Pressure (Bar)', color: text } },
          weightAxis: { type: 'linear', display: false, min: 0, max: 50 },
        },
        plugins: {
          legend: { labels: { color: text, usePointStyle: true, pointStyle: 'line', filter: (item) => ![2, 4].includes(item.datasetIndex) } },
        },
      },
    });
  }

  // One new reading: temperature, pressure, target temperature, weight, target weight.
  function add(label, temp, pressure, targetTemp, weight, targetWeight) {
    if (!chart) return;
    const values = [temp, pressure, targetTemp, weight, targetWeight];
    chart.data.labels.push(label);
    values.forEach((v, i) => chart.data.datasets[i].data.push(v));
    if (chart.data.labels.length > MAX_POINTS) {
      chart.data.labels.shift();
      chart.data.datasets.forEach((d) => d.data.shift());
    }
    chart.update();
  }

  return { create, add };
})();
