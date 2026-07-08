// Clay config. Platform differences are handled by Clay capabilities:
// - HEALTH items disappear on watches without the health API (aplite)
// - color pickers auto-collapse to a black/white choice on B&W watches
module.exports = [
  {
    type: 'heading',
    defaultValue: 'Starry'
  },
  {
    type: 'section',
    items: [
      {
        type: 'heading',
        defaultValue: 'Display'
      },
      {
        type: 'toggle',
        messageKey: 'showBattery',
        label: 'Show battery (Moon)',
        defaultValue: true
      },
      {
        type: 'select',
        messageKey: 'showActivity',
        label: 'Show activity (Planet)',
        defaultValue: '0',
        capabilities: ['HEALTH'],
        options: [
          { label: 'Disabled', value: '0' },
          { label: 'Step Count', value: '1' },
          { label: 'Calories Burned', value: '2' },
          { label: 'Distance Walked', value: '3' },
          { label: 'Minutes Active', value: '4' }
        ]
      },
      {
        type: 'color',
        messageKey: 'starColor',
        label: 'Star color',
        defaultValue: 'FFFFFF',
        sunlight: true
      },
      {
        type: 'color',
        messageKey: 'vacuumColor',
        label: 'Vacuum color',
        defaultValue: '000000',
        sunlight: true
      }
    ]
  },
  {
    type: 'section',
    capabilities: ['HEALTH'],
    items: [
      {
        type: 'heading',
        defaultValue: 'Goals'
      },
      {
        type: 'text',
        defaultValue: 'Leave a goal at 0 to use your 30-day average automatically.'
      },
      {
        type: 'input',
        messageKey: 'goalSteps',
        label: 'Steps goal',
        defaultValue: '0',
        attributes: { type: 'number', min: '0' }
      },
      {
        type: 'input',
        messageKey: 'goalCalories',
        label: 'Calories goal (kcal)',
        defaultValue: '0',
        attributes: { type: 'number', min: '0' }
      },
      {
        type: 'input',
        messageKey: 'goalDistance',
        label: 'Distance goal (meters)',
        defaultValue: '0',
        attributes: { type: 'number', min: '0' }
      },
      {
        type: 'input',
        messageKey: 'goalActiveMinutes',
        label: 'Active minutes goal',
        defaultValue: '0',
        attributes: { type: 'number', min: '0' }
      }
    ]
  },
  {
    type: 'section',
    items: [
      {
        type: 'heading',
        defaultValue: 'Support'
      },
      {
        type: 'text',
        defaultValue: 'Enjoying Starry? <a href="https://paypal.me/yuriygalanter">Donate!</a>'
      }
    ]
  },
  {
    type: 'submit',
    defaultValue: 'Save Settings'
  }
];
