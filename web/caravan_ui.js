/* Caravan control page for the redarc_rbus ESPHome component.
 *
 * Replaces the stock ESPHome page (web_server js_include). One screen for daily use (battery,
 * charging, water tanks and every output switch), with Settings and Logs as pages of their own.
 *
 * Entities are found by name, so the page adapts to the config:
 *   - "Channel Map" (text sensor, "Name=node.channel;...") ties each switch and tank to its
 *     R-Bus output, and "Switch Names" (read from the RedVision system) supplies the names the
 *     owner gave them there. Generic names ("Dimmable Output 3") are ignored.
 *   - "Page Layout 1".."4" (text) keep the owner's own name, icon and show/hide choice for each
 *     switch, "Page Title" (text) the title, "Page Theme" and "Page Mode" (selects) the colours.
 *     "Fitted In" (select) is what the unit is fitted in, and the wording follows it (worded).
 *     They live on the unit, so every phone shows the same page.
 *   - A template (templates/ in the project) fills in the page layout and "All Lights Group"
 *     for one brand or model. Templates come with the page, from the project's website, or from
 *     a file, and the owner's own setup can be saved as one.
 *   - switches matching CONFIRM_OFF ask before turning off, and carry a shield.
 *   - "Master Power" and "Locked Outputs" (text sensors) show what RedVision's Master Switch holds
 *     off. Those switches carry a padlock, as on the display, and don't switch.
 * Works without internet: no fonts, icons or scripts come from anywhere else.
 * Icons: Material Design Icons by Pictogrammers (Apache-2.0, see licenses/material-design-icons-LICENSE). */
(function () {
  'use strict';

  var CONFIRM_OFF = /fridge|freezer|inverter|starlink|router/i;
  var GENERIC = /^(dimmable |digital |analog |generic |remote )?(output|input)( \d+)?$|^dimmable output \d+$|^generic analog input \d+$|^output \d+$/i;
  var P = {"rain":"M9,12C9.53,12.14 9.85,12.69 9.71,13.22L8.41,18.05C8.27,18.59 7.72,18.9 7.19,18.76C6.65,18.62 6.34,18.07 6.5,17.54L7.78,12.71C7.92,12.17 8.47,11.86 9,12M13,12C13.53,12.14 13.85,12.69 13.71,13.22L11.64,20.95C11.5,21.5 10.95,21.8 10.41,21.66C9.88,21.5 9.56,20.97 9.7,20.43L11.78,12.71C11.92,12.17 12.47,11.86 13,12M17,12C17.53,12.14 17.85,12.69 17.71,13.22L16.41,18.05C16.27,18.59 15.72,18.9 15.19,18.76C14.65,18.62 14.34,18.07 14.5,17.54L15.78,12.71C15.92,12.17 16.47,11.86 17,12M17,10V9A5,5 0 0,0 12,4C9.5,4 7.45,5.82 7.06,8.19C6.73,8.07 6.37,8 6,8A3,3 0 0,0 3,11C3,12.11 3.6,13.08 4.5,13.6V13.59C5,13.87 5.14,14.5 4.87,14.96C4.59,15.43 4,15.6 3.5,15.32V15.33C2,14.47 1,12.85 1,11A5,5 0 0,1 6,6C7,3.65 9.3,2 12,2C15.43,2 18.24,4.66 18.5,8.03L19,8A4,4 0 0,1 23,12C23,13.5 22.2,14.77 21,15.46V15.46C20.5,15.73 19.91,15.57 19.63,15.09C19.36,14.61 19.5,14 20,13.72V13.72C20.6,13.37 21,12.73 21,12A2,2 0 0,0 19,10H17Z","more":"M16,12A2,2 0 0,1 18,10A2,2 0 0,1 20,12A2,2 0 0,1 18,14A2,2 0 0,1 16,12M10,12A2,2 0 0,1 12,10A2,2 0 0,1 14,12A2,2 0 0,1 12,14A2,2 0 0,1 10,12M4,12A2,2 0 0,1 6,10A2,2 0 0,1 8,12A2,2 0 0,1 6,14A2,2 0 0,1 4,12Z","level":"M4,8A2,2 0 0,0 2,10V14A2,2 0 0,0 4,16H20A2,2 0 0,0 22,14V10A2,2 0 0,0 20,8H4M4,10H7V14H4V10M9,10H11V14H9V10M13,10H15V14H13V10M17,10H20V14H17V10Z","close":"M19,6.41L17.59,5L12,10.59L6.41,5L5,6.41L10.59,12L5,17.59L6.41,19L12,13.41L17.59,19L19,17.59L13.41,12L19,6.41Z","extras":"M19,13H13V19H11V13H5V11H11V5H13V11H19V13Z","info":"M11,9H13V7H11M12,20C7.59,20 4,16.41 4,12C4,7.59 7.59,4 12,4C16.41,4 20,7.59 20,12C20,16.41 16.41,20 12,20M12,2A10,10 0 0,0 2,12A10,10 0 0,0 12,22A10,10 0 0,0 22,12A10,10 0 0,0 12,2M11,17H13V11H11V17Z","refresh":"M17.65,6.35C16.2,4.9 14.21,4 12,4A8,8 0 0,0 4,12A8,8 0 0,0 12,20C15.73,20 18.84,17.45 19.73,14H17.65C16.83,16.33 14.61,18 12,18A6,6 0 0,1 6,12A6,6 0 0,1 12,6C13.66,6 15.14,6.69 16.22,7.78L13,11H20V4L17.65,6.35Z","dim":"M12,18V6A6,6 0 0,1 18,12A6,6 0 0,1 12,18M20,15.31L23.31,12L20,8.69V4H15.31L12,0.69L8.69,4H4V8.69L0.69,12L4,15.31V20H8.69L12,23.31L15.31,20H20V15.31Z","chart":"M16,11.78L20.24,4.45L21.97,5.45L16.74,14.5L10.23,10.75L5.46,19H22V21H2V3H4V17.54L9.5,8L16,11.78Z","next":"M8.59,16.58L13.17,12L8.59,7.41L10,6L16,12L10,18L8.59,16.58Z","up":"M7.41,15.41L12,10.83L16.59,15.41L18,14L12,8L6,14L7.41,15.41Z","down":"M7.41,8.58L12,13.17L16.59,8.58L18,10L12,16L6,10L7.41,8.58Z","light":"M12,2A7,7 0 0,0 5,9C5,11.38 6.19,13.47 8,14.74V17A1,1 0 0,0 9,18H15A1,1 0 0,0 16,17V14.74C17.81,13.47 19,11.38 19,9A7,7 0 0,0 12,2M9,21A1,1 0 0,0 10,22H14A1,1 0 0,0 15,21V20H9V21Z","ceiling":"M8,9H11V4H13V9H16L20,17H4L8,9M14,18A2,2 0 0,1 12,20A2,2 0 0,1 10,18H14Z","bed":"M7 14C8.66 14 10 12.66 10 11C10 9.34 8.66 8 7 8C5.34 8 4 9.34 4 11C4 12.66 5.34 14 7 14M7 10C7.55 10 8 10.45 8 11C8 11.55 7.55 12 7 12C6.45 12 6 11.55 6 11C6 10.45 6.45 10 7 10M19 7H11V15H3V5H1V20H3V17H21V20H23V11C23 8.79 21.21 7 19 7M21 15H13V9H19C20.1 9 21 9.9 21 11Z","lamp":"M10.85,2L9.18,4.5L10.32,5.25L7.14,10C7.1,10 7.05,10 7,10A2,2 0 0,0 5,12C5,12.94 5.66,13.75 6.58,13.95L10.62,20H7V22H17V20H13L8.53,13.28C8.83,12.92 9,12.47 9,12C9,11.7 8.93,11.4 8.8,11.13L12,6.37C11.78,8.05 12.75,9.89 14.45,11L18.89,4.37C17.2,3.24 15.12,3.04 13.65,3.87L10.85,2M18.33,7L16.67,9.5C17.35,9.95 18.29,9.77 18.75,9.08C19.21,8.39 19,7.46 18.33,7Z","kitchen":"M18 10V7C18 5.34 16.66 4 15 4S12 5.34 12 7H14C14 6.45 14.45 6 15 6S16 6.45 16 7V10H8C9.1 10 10 9.1 10 8V4H4V8C4 9.1 4.9 10 6 10H2V12H4V20H20V12H22V10H18M13 18H11V12H13V18Z","sofa":"M12.5 7C12.5 5.89 13.39 5 14.5 5H18C19.1 5 20 5.9 20 7V9.16C18.84 9.57 18 10.67 18 11.97V14H12.5V7M6 11.96V14H11.5V7C11.5 5.89 10.61 5 9.5 5H6C4.9 5 4 5.9 4 7V9.15C5.16 9.56 6 10.67 6 11.96M20.66 10.03C19.68 10.19 19 11.12 19 12.12V15H5V12C5 10.9 4.11 10 3 10S1 10.9 1 12V17C1 18.1 1.9 19 3 19V21H5V19H19V21H21V19C22.1 19 23 18.1 23 17V12C23 10.79 21.91 9.82 20.66 10.03Z","toilet":"M9,22H17V19.5C19.41,17.87 21,15.12 21,12V4A2,2 0 0,0 19,2H15C13.89,2 13,2.9 13,4V12H3C3,15.09 5,18 9,19.5V22M5.29,14H18.71C18.14,15.91 16.77,17.5 15,18.33V20H11V18.33C9,18 5.86,15.91 5.29,14M15,4H19V12H15V4M16,5V8H18V5H16Z","spot":"M9,16.5L9.91,15.59L15.13,20.8L14.21,21.71L9,16.5M15.5,10L16.41,9.09L21.63,14.3L20.71,15.21L15.5,10M6.72,2.72L10.15,6.15L6.15,10.15L2.72,6.72C1.94,5.94 1.94,4.67 2.72,3.89L3.89,2.72C4.67,1.94 5.94,1.94 6.72,2.72M14.57,7.5L15.28,8.21L8.21,15.28L7.5,14.57L6.64,11.07L11.07,6.64L14.57,7.5Z","awning":"M5.06 7C4.63 7 4.22 7.14 3.84 7.42C3.46 7.7 3.24 8.06 3.14 8.5L2.11 12.91C1.86 14 2.06 14.92 2.69 15.73C2.81 15.85 2.93 15.97 3.04 16.07C3.63 16.64 4.28 17 5.22 17C6.16 17 6.91 16.59 7.47 16.05C8.1 16.67 8.86 17 9.8 17C10.64 17 11.44 16.63 12 16.07C12.68 16.7 13.45 17 14.3 17C15.17 17 15.91 16.67 16.54 16.05C17.11 16.62 17.86 17 18.81 17C19.76 17 20.43 16.65 21 16.06C21.09 15.97 21.18 15.87 21.28 15.77C21.94 14.95 22.14 14 21.89 12.91L20.86 8.5C20.73 8.06 20.5 7.7 20.13 7.42C19.77 7.14 19.38 7 18.94 7H5.06Z","strip":"M2.81,8.46L14.83,20.5L15.54,19.78L16.95,21.19L18.36,19.78L16.95,18.36L18.36,16.95L19.78,18.36L21.19,16.95L19.78,15.54L20.5,14.83L8.46,2.81L2.81,8.46M5.64,8.46L8.46,5.64L17.66,14.83L14.83,17.66L5.64,8.46M7.05,8.46L8.46,9.88L9.88,8.46L8.46,7.05L7.05,8.46M9.17,10.59L10.59,12L12,10.59L10.59,9.17L9.17,10.59M11.29,12.71L12.71,14.12L14.12,12.71L12.71,11.29L11.29,12.71M13.41,14.83L14.83,16.24L16.24,14.83L14.83,13.41L13.41,14.83Z","tunnel":"M12 2C6.5 2 2 6.5 2 12V22H22V12C22 6.5 17.5 2 12 2M7.1 5.69C8.21 4.83 9.54 4.25 11 4.07V6.09C10.09 6.24 9.25 6.6 8.53 7.11L7.1 5.69M15.47 7.11C14.75 6.6 13.91 6.24 13 6.09V4.07C14.46 4.25 15.79 4.83 16.9 5.69L15.47 7.11M5.69 7.1L7.11 8.53C6.6 9.25 6.24 10.09 6.09 11H4.07C4.25 9.54 4.83 8.21 5.69 7.1M6 13V15.5H4V13H6M4 20V17.5H6V20H4M16.89 8.53L18.31 7.1C19.17 8.21 19.75 9.54 19.93 11H17.91C17.76 10.09 17.4 9.25 16.89 8.53M18 13H20V15.5H18V13M18 20V17.5H20V20H18Z","door":"M8,3C6.89,3 6,3.89 6,5V21H18V5C18,3.89 17.11,3 16,3H8M8,5H16V19H8V5M13,11V13H15V11H13Z","group":"M15 14V16A1 1 0 0 1 14 17H10A1 1 0 0 1 9 16V14A5 5 0 1 1 15 14M14 18H10V19A1 1 0 0 0 11 20H13A1 1 0 0 0 14 19M7 19V18H5V19A1 1 0 0 0 6 20H7.17A2.93 2.93 0 0 1 7 19M5 10A6.79 6.79 0 0 1 5.68 7A4 4 0 0 0 4 14.45V16A1 1 0 0 0 5 17H7V14.88A6.92 6.92 0 0 1 5 10M17 18V19A2.93 2.93 0 0 1 16.83 20H18A1 1 0 0 0 19 19V18M18.32 7A6.79 6.79 0 0 1 19 10A6.92 6.92 0 0 1 17 14.88V17H19A1 1 0 0 0 20 16V14.45A4 4 0 0 0 18.32 7Z","fan":"M12,11A1,1 0 0,0 11,12A1,1 0 0,0 12,13A1,1 0 0,0 13,12A1,1 0 0,0 12,11M12.5,2C17,2 17.11,5.57 14.75,6.75C13.76,7.24 13.32,8.29 13.13,9.22C13.61,9.42 14.03,9.73 14.35,10.13C18.05,8.13 22.03,8.92 22.03,12.5C22.03,17 18.46,17.1 17.28,14.73C16.78,13.74 15.72,13.3 14.79,13.11C14.59,13.59 14.28,14 13.88,14.34C15.87,18.03 15.08,22 11.5,22C7,22 6.91,18.42 9.27,17.24C10.25,16.75 10.69,15.71 10.89,14.79C10.4,14.59 9.97,14.27 9.65,13.87C5.96,15.85 2,15.07 2,11.5C2,7 5.56,6.89 6.74,9.26C7.24,10.25 8.29,10.68 9.22,10.87C9.41,10.39 9.73,9.97 10.14,9.65C8.15,5.96 8.94,2 12.5,2Z","aircon":"M6.59,0.66C8.93,-1.15 11.47,1.06 12.04,4.5C12.47,4.5 12.89,4.62 13.27,4.84C13.79,4.24 14.25,3.42 14.07,2.5C13.65,0.35 16.06,-1.39 18.35,1.58C20.16,3.92 17.95,6.46 14.5,7.03C14.5,7.46 14.39,7.89 14.16,8.27C14.76,8.78 15.58,9.24 16.5,9.06C18.63,8.64 20.38,11.04 17.41,13.34C15.07,15.15 12.53,12.94 11.96,9.5C11.53,9.5 11.11,9.37 10.74,9.15C10.22,9.75 9.75,10.58 9.93,11.5C10.35,13.64 7.94,15.39 5.65,12.42C3.83,10.07 6.05,7.53 9.5,6.97C9.5,6.54 9.63,6.12 9.85,5.74C9.25,5.23 8.43,4.76 7.5,4.94C5.37,5.36 3.62,2.96 6.59,0.66M5,16H7A2,2 0 0,1 9,18V24H7V22H5V24H3V18A2,2 0 0,1 5,16M5,18V20H7V18H5M12.93,16H15L12.07,24H10L12.93,16M18,16H21V18H18V22H21V24H18A2,2 0 0,1 16,22V18A2,2 0 0,1 18,16Z","pump":"M19,14.5C19,14.5 21,16.67 21,18A2,2 0 0,1 19,20A2,2 0 0,1 17,18C17,16.67 19,14.5 19,14.5M5,18V9A2,2 0 0,1 3,7A2,2 0 0,1 5,5V4A2,2 0 0,1 7,2H9A2,2 0 0,1 11,4V5H19A2,2 0 0,1 21,7V9L21,11A1,1 0 0,1 22,12A1,1 0 0,1 21,13H17A1,1 0 0,1 16,12A1,1 0 0,1 17,11V9H11V18H12A2,2 0 0,1 14,20V22H2V20A2,2 0 0,1 4,18H5Z","water":"M12,20A6,6 0 0,1 6,14C6,10 12,3.25 12,3.25C12,3.25 18,10 18,14A6,6 0 0,1 12,20Z","grey":"M16 14V12H17.61C17.85 12.71 18 13.39 18 14H16M15.58 8C15.12 7.29 14.65 6.61 14.2 6H14V8H15.58M16 12V10H14V12H16M16 8.68V10H16.74C16.5 9.56 16.26 9.11 16 8.68M12 16V14H14V12H12V10H14V8H12V6H14V5.73C12.9 4.26 12 3.25 12 3.25S6 10 6 14C6 17.31 8.69 20 12 20V18H14V16H12M14 19.65C14.75 19.39 15.42 19 16 18.46V18H14V19.65M14 16H16V14H14V16M16 18H16.46C17 17.42 17.39 16.75 17.65 16H16V18Z","shower":"M21,14V15C21,16.91 19.93,18.57 18.35,19.41L19,22H17L16.5,20C16.33,20 16.17,20 16,20H8C7.83,20 7.67,20 7.5,20L7,22H5L5.65,19.41C4.07,18.57 3,16.91 3,15V14H2V12H20V5A1,1 0 0,0 19,4C18.5,4 18.12,4.34 18,4.79C18.63,5.33 19,6.13 19,7H13A3,3 0 0,1 16,4C16.06,4 16.11,4 16.17,4C16.58,2.84 17.69,2 19,2A3,3 0 0,1 22,5V14H21V14M19,14H5V15A3,3 0 0,0 8,18H16A3,3 0 0,0 19,15V14Z","boiler":"M8 2C6.89 2 6 2.89 6 4V16C6 17.11 6.89 18 8 18H9V20H6V22H9C10.11 22 11 21.11 11 20V18H13V20C13 21.11 13.89 22 15 22H18V20H15V18H16C17.11 18 18 17.11 18 16V4C18 2.89 17.11 2 16 2H8M12 4.97A2 2 0 0 1 14 6.97A2 2 0 0 1 12 8.97A2 2 0 0 1 10 6.97A2 2 0 0 1 12 4.97M10 14.5H14V16H10V14.5Z","fridge":"M7,2H17A2,2 0 0,1 19,4V9H5V4A2,2 0 0,1 7,2M19,19A2,2 0 0,1 17,21V22H15V21H9V22H7V21A2,2 0 0,1 5,19V10H19V19M8,5V7H10V5H8M8,12V15H10V12H8Z","socket":"M4.22,2A2.22,2.22 0 0,0 2,4.22V19.78C2,21 3,22 4.22,22H19.78A2.22,2.22 0 0,0 22,19.78V4.22C22,3 21,2 19.78,2H4.22M12,4A8,8 0 0,1 20,12A8,8 0 0,1 12,20A8,8 0 0,1 4,12A8,8 0 0,1 12,4M8.27,7.54L6.27,11L8,12L10,8.54L8.27,7.54M15.73,7.54L14,8.54L16,12L17.73,11L15.73,7.54M11,14V18H13V14H11Z","plug":"M16,7V3H14V7H10V3H8V7H8C7,7 6,8 6,9V14.5L9.5,18V21H14.5V18L18,14.5V9C18,8 17,7 16,7Z","bolt":"M7,2V13H10V22L17,10H13L17,2H7Z","power":"M16.56,5.44L15.11,6.89C16.84,7.94 18,9.83 18,12A6,6 0 0,1 12,18A6,6 0 0,1 6,12C6,9.83 7.16,7.94 8.88,6.88L7.44,5.44C5.36,6.88 4,9.28 4,12A8,8 0 0,0 12,20A8,8 0 0,0 20,12C20,9.28 18.64,6.88 16.56,5.44M13,3H11V13H13","tv":"M21,17H3V5H21M21,3H3A2,2 0 0,0 1,5V17A2,2 0 0,0 3,19H8V21H16V19H21A2,2 0 0,0 23,17V5A2,2 0 0,0 21,3Z","apple":"M18.71,19.5C17.88,20.74 17,21.95 15.66,21.97C14.32,22 13.89,21.18 12.37,21.18C10.84,21.18 10.37,21.95 9.1,22C7.79,22.05 6.8,20.68 5.96,19.47C4.25,17 2.94,12.45 4.7,9.39C5.57,7.87 7.13,6.91 8.82,6.88C10.1,6.86 11.32,7.75 12.11,7.75C12.89,7.75 14.37,6.68 15.92,6.84C16.57,6.87 18.39,7.1 19.56,8.82C19.47,8.88 17.39,10.1 17.41,12.63C17.44,15.65 20.06,16.66 20.09,16.67C20.06,16.74 19.67,18.11 18.71,19.5M13,3.5C13.73,2.67 14.94,2.04 15.94,2C16.07,3.17 15.6,4.35 14.9,5.19C14.21,6.04 13.07,6.7 11.95,6.61C11.8,5.46 12.36,4.26 13,3.5Z","radio":"M20,6A2,2 0 0,1 22,8V20A2,2 0 0,1 20,22H4A2,2 0 0,1 2,20V8C2,7.15 2.53,6.42 3.28,6.13L15.71,1L16.47,2.83L8.83,6H20M20,8H4V12H16V10H18V12H20V8M7,14A3,3 0 0,0 4,17A3,3 0 0,0 7,20A3,3 0 0,0 10,17A3,3 0 0,0 7,14Z","speaker":"M12,12A3,3 0 0,0 9,15A3,3 0 0,0 12,18A3,3 0 0,0 15,15A3,3 0 0,0 12,12M12,20A5,5 0 0,1 7,15A5,5 0 0,1 12,10A5,5 0 0,1 17,15A5,5 0 0,1 12,20M12,4A2,2 0 0,1 14,6A2,2 0 0,1 12,8C10.89,8 10,7.1 10,6C10,4.89 10.89,4 12,4M17,2H7C5.89,2 5,2.89 5,4V20A2,2 0 0,0 7,22H17A2,2 0 0,0 19,20V4C19,2.89 18.1,2 17,2Z","gps":"M12,11.5A2.5,2.5 0 0,1 9.5,9A2.5,2.5 0 0,1 12,6.5A2.5,2.5 0 0,1 14.5,9A2.5,2.5 0 0,1 12,11.5M12,2A7,7 0 0,0 5,9C5,14.25 12,22 12,22C12,22 19,14.25 19,9A7,7 0 0,0 12,2Z","sat":"M11.62,1L17.28,6.67L15.16,8.79L13.04,6.67L11.62,8.09L13.95,10.41L12.79,11.58L13.24,12.04C14.17,11.61 15.31,11.77 16.07,12.54L12.54,16.07C11.77,15.31 11.61,14.17 12.04,13.24L11.58,12.79L10.41,13.95L8.09,11.62L6.67,13.04L8.79,15.16L6.67,17.28L1,11.62L3.14,9.5L5.26,11.62L6.67,10.21L3.84,7.38C3.06,6.6 3.06,5.33 3.84,4.55L4.55,3.84C5.33,3.06 6.6,3.06 7.38,3.84L10.21,6.67L11.62,5.26L9.5,3.14L11.62,1M18,14A4,4 0 0,1 14,18V16A2,2 0 0,0 16,14H18M22,14A8,8 0 0,1 14,22V20A6,6 0 0,0 20,14H22Z","router":"M20.2,5.9L21,5.1C19.6,3.7 17.8,3 16,3C14.2,3 12.4,3.7 11,5.1L11.8,5.9C13,4.8 14.5,4.2 16,4.2C17.5,4.2 19,4.8 20.2,5.9M19.3,6.7C18.4,5.8 17.2,5.3 16,5.3C14.8,5.3 13.6,5.8 12.7,6.7L13.5,7.5C14.2,6.8 15.1,6.5 16,6.5C16.9,6.5 17.8,6.8 18.5,7.5L19.3,6.7M19,13H17V9H15V13H5A2,2 0 0,0 3,15V19A2,2 0 0,0 5,21H19A2,2 0 0,0 21,19V15A2,2 0 0,0 19,13M8,18H6V16H8V18M11.5,18H9.5V16H11.5V18M15,18H13V16H15V18Z","air":"M11,13H13V15H11V13M11,5H13V11H11V5M17,4.76C18.86,6.19 20,8.61 20,11C20,14 18.33,16.64 15.86,18H8.14C5.67,16.64 4,14 4,11C4,8.61 5.09,6.17 7,4.76V2H5V3.86C3.15,5.68 2,8.2 2,11C2,13.8 3.15,16.32 5,18.14V22H7V20H9V22H11V20H13V22H15V20H17V22H19V18.14C20.85,16.32 22,13.8 22,11C22,8.2 20.85,5.68 19,3.86V2H17V4.76Z","coffee":"M2,21H20V19H2M20,8H18V5H20M20,3H4V13A4,4 0 0,0 8,17H14A4,4 0 0,0 18,13V10H20A2,2 0 0,0 22,8V5C22,3.89 21.1,3 20,3Z","fire":"M15.9,18.5L21.9,20.1L21.5,22L12.1,19.5L2.7,22L2.2,20.1L8.2,18.5L2.1,16.9L2.6,15L12,17.5L21.4,15L21.9,16.9L15.9,18.5M16.07,7.92C15.91,7.7 15.71,7.5 15.5,7.33C15.05,6.9 14.5,6.59 14.06,6.13C13,5.08 12.79,3.34 13.44,2C12.79,2.17 12.18,2.54 11.67,2.95C9.84,4.46 9.11,7.1 10,9.38C10,9.45 10.04,9.53 10.04,9.62C10.04,9.78 9.93,9.92 9.79,10C9.63,10.05 9.46,10 9.33,9.9C9.28,9.86 9.25,9.82 9.22,9.77C8.42,8.74 8.29,7.26 8.84,6.07C7.65,7.06 7,8.72 7.11,10.29C7.13,10.65 7.18,11 7.3,11.36C7.41,11.8 7.59,12.23 7.82,12.61C8.57,13.86 9.9,14.76 11.32,14.94C12.84,15.14 14.46,14.85 15.63,13.79C16.93,12.59 17.4,10.67 16.71,9L16.61,8.83C16.47,8.5 16.28,8.2 16.04,7.93L16.07,7.92M13.83,12.47C13.63,12.65 13.31,12.83 13.05,12.91C12.26,13.19 11.46,12.79 11,12.31C11.84,12.11 12.34,11.47 12.5,10.83C12.61,10.25 12.39,9.78 12.29,9.22C12.21,8.69 12.22,8.23 12.42,7.73C12.55,8 12.69,8.28 12.86,8.5C13.41,9.22 14.27,9.54 14.45,10.5C14.47,10.63 14.5,10.72 14.5,10.83C14.5,11.43 14.26,12.07 13.82,12.47","star":"M12,17.27L18.18,21L16.54,13.97L22,9.24L14.81,8.62L12,2L9.19,8.62L2,9.24L7.45,13.97L5.82,21L12,17.27Z","car":"M5,11L6.5,6.5H17.5L19,11M17.5,16A1.5,1.5 0 0,1 16,14.5A1.5,1.5 0 0,1 17.5,13A1.5,1.5 0 0,1 19,14.5A1.5,1.5 0 0,1 17.5,16M6.5,16A1.5,1.5 0 0,1 5,14.5A1.5,1.5 0 0,1 6.5,13A1.5,1.5 0 0,1 8,14.5A1.5,1.5 0 0,1 6.5,16M18.92,6C18.72,5.42 18.16,5 17.5,5H6.5C5.84,5 5.28,5.42 5.08,6L3,12V20A1,1 0 0,0 4,21H5A1,1 0 0,0 6,20V19H18V20A1,1 0 0,0 19,21H20A1,1 0 0,0 21,20V12L18.92,6Z","sun":"M3.55 19.09L4.96 20.5L6.76 18.71L5.34 17.29M12 6C8.69 6 6 8.69 6 12S8.69 18 12 18 18 15.31 18 12C18 8.68 15.31 6 12 6M20 13H23V11H20M17.24 18.71L19.04 20.5L20.45 19.09L18.66 17.29M20.45 5L19.04 3.6L17.24 5.39L18.66 6.81M13 1H11V4H13M6.76 5.39L4.96 3.6L3.55 5L5.34 6.81L6.76 5.39M1 13H4V11H1M13 20H11V23H13","battery":"M4,3V6H1V20H23V6H20V3H14V6H10V3H4M3,8H21V18H3V8M15,10V12H13V14H15V16H17V14H19V12H17V10H15M5,12V14H11V12H5Z","gear":"M12,15.5A3.5,3.5 0 0,1 8.5,12A3.5,3.5 0 0,1 12,8.5A3.5,3.5 0 0,1 15.5,12A3.5,3.5 0 0,1 12,15.5M19.43,12.97C19.47,12.65 19.5,12.33 19.5,12C19.5,11.67 19.47,11.34 19.43,11L21.54,9.37C21.73,9.22 21.78,8.95 21.66,8.73L19.66,5.27C19.54,5.05 19.27,4.96 19.05,5.05L16.56,6.05C16.04,5.66 15.5,5.32 14.87,5.07L14.5,2.42C14.46,2.18 14.25,2 14,2H10C9.75,2 9.54,2.18 9.5,2.42L9.13,5.07C8.5,5.32 7.96,5.66 7.44,6.05L4.95,5.05C4.73,4.96 4.46,5.05 4.34,5.27L2.34,8.73C2.21,8.95 2.27,9.22 2.46,9.37L4.57,11C4.53,11.34 4.5,11.67 4.5,12C4.5,12.33 4.53,12.65 4.57,12.97L2.46,14.63C2.27,14.78 2.21,15.05 2.34,15.27L4.34,18.73C4.46,18.95 4.73,19.03 4.95,18.95L7.44,17.94C7.96,18.34 8.5,18.68 9.13,18.93L9.5,21.58C9.54,21.82 9.75,22 10,22H14C14.25,22 14.46,21.82 14.5,21.58L14.87,18.93C15.5,18.67 16.04,18.34 16.56,17.94L19.05,18.95C19.27,19.03 19.54,18.95 19.66,18.73L21.66,15.27C21.78,15.05 21.73,14.78 21.54,14.63L19.43,12.97Z","back":"M20,11V13H8L13.5,18.5L12.08,19.92L4.16,12L12.08,4.08L13.5,5.5L8,11H20Z","guard":"M12,1L3,5V11C3,16.55 6.84,21.74 12,23C17.16,21.74 21,16.55 21,11V5L12,1Z","alert":"M13,14H11V10H13M13,18H11V16H13M1,21H23L12,2L1,21Z","lock":"M12,17A2,2 0 0,0 14,15C14,13.89 13.1,13 12,13A2,2 0 0,0 10,15A2,2 0 0,0 12,17M18,8A2,2 0 0,1 20,10V20A2,2 0 0,1 18,22H6A2,2 0 0,1 4,20V10C4,8.89 4.9,8 6,8H7V6A5,5 0 0,1 12,1A5,5 0 0,1 17,6V8H18M12,3A3,3 0 0,0 9,6V8H15V6A3,3 0 0,0 12,3Z","eye":"M12,9A3,3 0 0,0 9,12A3,3 0 0,0 12,15A3,3 0 0,0 15,12A3,3 0 0,0 12,9M12,17A5,5 0 0,1 7,12A5,5 0 0,1 12,7A5,5 0 0,1 17,12A5,5 0 0,1 12,17M12,4.5C7,4.5 2.73,7.61 1,12C2.73,16.39 7,19.5 12,19.5C17,19.5 21.27,16.39 23,12C21.27,7.61 17,4.5 12,4.5Z","eyeoff":"M11.83,9L15,12.16C15,12.11 15,12.05 15,12A3,3 0 0,0 12,9C11.94,9 11.89,9 11.83,9M7.53,9.8L9.08,11.35C9.03,11.56 9,11.77 9,12A3,3 0 0,0 12,15C12.22,15 12.44,14.97 12.65,14.92L14.2,16.47C13.53,16.8 12.79,17 12,17A5,5 0 0,1 7,12C7,11.21 7.2,10.47 7.53,9.8M2,4.27L4.28,6.55L4.73,7C3.08,8.3 1.78,10 1,12C2.73,16.39 7,19.5 12,19.5C13.55,19.5 15.03,19.2 16.38,18.66L16.81,19.08L19.73,22L21,20.73L3.27,3M12,7A5,5 0 0,1 17,12C17,12.64 16.87,13.26 16.64,13.82L19.57,16.75C21.07,15.5 22.27,13.86 23,12C21.27,7.61 17,4.5 12,4.5C10.6,4.5 9.26,4.75 8,5.2L10.17,7.35C10.74,7.13 11.35,7 12,7Z","pencil":"M20.71,7.04C21.1,6.65 21.1,6 20.71,5.63L18.37,3.29C18,2.9 17.35,2.9 16.96,3.29L15.12,5.12L18.87,8.87M3,17.25V21H6.75L17.81,9.93L14.06,6.18L3,17.25Z","check":"M21,7L9,19L3.5,13.5L4.91,12.09L9,16.17L19.59,5.59L21,7Z","wifi":"M12,21L15.6,16.2C14.6,15.45 13.35,15 12,15C10.65,15 9.4,15.45 8.4,16.2L12,21M12,3C7.95,3 4.21,4.34 1.2,6.6L3,9C5.5,7.12 8.62,6 12,6C15.38,6 18.5,7.12 21,9L22.8,6.6C19.79,4.34 16.05,3 12,3M12,9C9.3,9 6.81,9.89 4.8,11.4L6.6,13.8C8.1,12.67 9.97,12 12,12C14.03,12 15.9,12.67 17.4,13.8L19.2,11.4C17.19,9.89 14.7,9 12,9Z","bt":"M14.88,16.29L13,18.17V14.41M13,5.83L14.88,7.71L13,9.58M17.71,7.71L12,2H11V9.58L6.41,5L5,6.41L10.59,12L5,17.58L6.41,19L11,14.41V22H12L17.71,16.29L13.41,12L17.71,7.71Z","shield":"M12,1L3,5V11C3,16.55 6.84,21.74 12,23C17.16,21.74 21,16.55 21,11V5L12,1M12,7C13.4,7 14.8,8.1 14.8,9.5V11C15.4,11 16,11.6 16,12.3V15.8C16,16.4 15.4,17 14.7,17H9.2C8.6,17 8,16.4 8,15.7V12.2C8,11.6 8.6,11 9.2,11V9.5C9.2,8.1 10.6,7 12,7M12,8.2C11.2,8.2 10.5,8.7 10.5,9.5V11H13.5V9.5C13.5,8.7 12.8,8.2 12,8.2Z","palette":"M17.5,12A1.5,1.5 0 0,1 16,10.5A1.5,1.5 0 0,1 17.5,9A1.5,1.5 0 0,1 19,10.5A1.5,1.5 0 0,1 17.5,12M14.5,8A1.5,1.5 0 0,1 13,6.5A1.5,1.5 0 0,1 14.5,5A1.5,1.5 0 0,1 16,6.5A1.5,1.5 0 0,1 14.5,8M9.5,8A1.5,1.5 0 0,1 8,6.5A1.5,1.5 0 0,1 9.5,5A1.5,1.5 0 0,1 11,6.5A1.5,1.5 0 0,1 9.5,8M6.5,12A1.5,1.5 0 0,1 5,10.5A1.5,1.5 0 0,1 6.5,9A1.5,1.5 0 0,1 8,10.5A1.5,1.5 0 0,1 6.5,12M12,3A9,9 0 0,0 3,12A9,9 0 0,0 12,21A1.5,1.5 0 0,0 13.5,19.5C13.5,19.11 13.35,18.76 13.11,18.5C12.88,18.23 12.73,17.88 12.73,17.5A1.5,1.5 0 0,1 14.23,16H16A5,5 0 0,0 21,11C21,6.58 16.97,3 12,3Z","list":"M7,5H21V7H7V5M7,13V11H21V13H7M4,4.5A1.5,1.5 0 0,1 5.5,6A1.5,1.5 0 0,1 4,7.5A1.5,1.5 0 0,1 2.5,6A1.5,1.5 0 0,1 4,4.5M4,10.5A1.5,1.5 0 0,1 5.5,12A1.5,1.5 0 0,1 4,13.5A1.5,1.5 0 0,1 2.5,12A1.5,1.5 0 0,1 4,10.5M7,19V17H21V19H7M4,16.5A1.5,1.5 0 0,1 5.5,18A1.5,1.5 0 0,1 4,19.5A1.5,1.5 0 0,1 2.5,18A1.5,1.5 0 0,1 4,16.5Z","text":"M14,17H7V15H14M17,13H7V11H17M17,9H7V7H17M19,3H5C3.89,3 3,3.89 3,5V19A2,2 0 0,0 5,21H19A2,2 0 0,0 21,19V5C21,3.89 20.1,3 19,3Z","moon":"M17.75,4.09L15.22,6.03L16.13,9.09L13.5,7.28L10.87,9.09L11.78,6.03L9.25,4.09L12.44,4L13.5,1L14.56,4L17.75,4.09M21.25,11L19.61,12.25L20.2,14.23L18.5,13.06L16.8,14.23L17.39,12.25L15.75,11L17.81,10.95L18.5,9L19.19,10.95L21.25,11M18.97,15.95C19.8,15.87 20.69,17.05 20.16,17.8C19.84,18.25 19.5,18.67 19.08,19.07C15.17,23 8.84,23 4.94,19.07C1.03,15.17 1.03,8.83 4.94,4.93C5.34,4.53 5.76,4.17 6.21,3.85C6.96,3.32 8.14,4.21 8.06,5.04C7.79,7.9 8.75,10.87 10.95,13.06C13.14,15.26 16.1,16.22 18.97,15.95M17.33,17.97C14.5,17.81 11.7,16.64 9.53,14.5C7.36,12.31 6.2,9.5 6.04,6.68C3.23,9.82 3.34,14.64 6.35,17.66C9.37,20.67 14.19,20.78 17.33,17.97Z","tone":"M7.5,2C5.71,3.15 4.5,5.18 4.5,7.5C4.5,9.82 5.71,11.85 7.53,13C4.46,13 2,10.54 2,7.5A5.5,5.5 0 0,1 7.5,2M19.07,3.5L20.5,4.93L4.93,20.5L3.5,19.07L19.07,3.5M12.89,5.93L11.41,5L9.97,6L10.39,4.3L9,3.24L10.75,3.12L11.33,1.47L12,3.1L13.73,3.13L12.38,4.26L12.89,5.93M9.59,9.54L8.43,8.81L7.31,9.59L7.65,8.27L6.56,7.44L7.92,7.35L8.37,6.06L8.88,7.33L10.24,7.36L9.19,8.23L9.59,9.54M19,13.5A5.5,5.5 0 0,1 13.5,19C12.28,19 11.15,18.6 10.24,17.93L17.93,10.24C18.6,11.15 19,12.28 19,13.5M14.6,20.08L17.37,18.93L17.13,22.28L14.6,20.08M18.93,17.38L20.08,14.61L22.28,17.15L18.93,17.38M20.08,12.42L18.94,9.64L22.28,9.88L20.08,12.42M9.63,18.93L12.4,20.08L9.87,22.27L9.63,18.93Z"};
  // Icons offered in the picker, in this order.
  var PICK = ['light', 'ceiling', 'group', 'lamp', 'bed', 'kitchen', 'sofa', 'toilet', 'spot', 'strip', 'awning', 'tunnel', 'door',
    'fan', 'aircon', 'pump', 'water', 'grey', 'shower', 'boiler', 'fridge', 'socket', 'plug', 'bolt', 'power', 'tv', 'apple',
    'radio', 'speaker', 'gps', 'sat', 'router', 'air', 'coffee', 'fire', 'star'];
  function ic(n, s) {
    s = s || 24;
    return '<svg width="' + s + '" height="' + s + '" viewBox="0 0 24 24" fill="currentColor" aria-hidden="true"><path d="' + (P[n] || P.power) + '"/></svg>';
  }

  var THEMES = {
    spring: 'Spring', summer: 'Summer', autumn: 'Autumn', winter: 'Winter'
  };

  /* ------------------------------------------------------------ languages */
  // Translations of the page's English text, one per file in web/lang/ (see web/lang/README.md),
  // filled in by the release build. Each maps the English text to the translation; "{x}" stands
  // for a number or name. Text a language does not cover stays in English.
  var LANGS = {};   // filled in from web/lang/ by the release build
  var langPick = '';
  try { langPick = localStorage.getItem('openarc.lang') || ''; } catch (e) {}
  var dict = null, dictPats = [];
  function own(o, k) { return Object.prototype.hasOwnProperty.call(o, k); }
  function pickLang() {
    var want = langPick ? [langPick] : (navigator.languages || [navigator.language || '']);
    dict = null; dictPats = [];
    var code = 'en-AU';
    for (var i = 0; i < want.length && !dict; i++) {
      var c = String(want[i] || '').toLowerCase();
      if (c === 'en' || c.indexOf('en-') === 0) break;   // English asked for before any we have
      var base = c.split('-')[0], hit = own(LANGS, c) ? c : own(LANGS, base) ? base : '';
      if (hit) { dict = LANGS[hit]; code = hit; }
    }
    document.documentElement.lang = code;
    if (!dict) return;
    Object.keys(dict).forEach(function (k) {
      if (k.charAt(0) === '@' || k.indexOf('{') < 0 || !dict[k]) return;
      var names = [];
      var re = k.replace(/[.*+?^$()|[\]\\]/g, '\\$&').replace(/\{(\w+)\}/g, function (m, n) { names.push(n); return /^(n|total)$/.test(n) ? '([\\d.,]+)' : '(.+?)'; });
      dictPats.push({ re: new RegExp('^' + re + '$'), names: names, to: dict[k], len: k.length });
    });
    dictPats.sort(function (a, b) { return b.len - a.len; });
  }
  pickLang();
  // One piece of text in the chosen language, or as it is. A "{x}" part of a pattern is translated
  // too when it is text the language covers, such as a step name.
  function tr(s) {
    if (!dict || !s) return s;
    var m = /^(\s*)([\s\S]*?)(\s*)$/.exec(s), core = m[2];
    if (!core || !/[A-Za-z]/.test(core)) return s;
    if (keep[core]) return s;   // a switch, tank or van name, as its owner set it
    var to = own(dict, core) && typeof dict[core] === 'string' ? dict[core] : '';
    if (!to) {
      for (var i = 0; i < dictPats.length && !to; i++) {
        var p = dictPats[i], r = p.re.exec(core);
        if (r) to = p.to.replace(/\{(\w+)\}/g, function (x, n) { var j = p.names.indexOf(n); return j < 0 ? x : tr(r[j + 1]); });
      }
    }
    return to ? m[1] + to + m[3] : s;
  }
  // Translates the text and the placeholder, title, label and alt of everything under el. The log
  // and anything marked translate="no" stay as they are.
  var TR_ATTRS = ['placeholder', 'title', 'aria-label', 'alt'];
  var keep = {};
  function trTree(el) {
    if (!dict) return;
    keep = names();
    var w = document.createTreeWalker(el, NodeFilter.SHOW_ELEMENT | NodeFilter.SHOW_TEXT, {
      acceptNode: function (n) {
        if (n.nodeType === 1) return n.getAttribute('translate') === 'no' || n.tagName === 'SCRIPT' || n.tagName === 'STYLE' || (n.tagName === 'MAIN' && /\blogs\b/.test(n.className)) ? NodeFilter.FILTER_REJECT : NodeFilter.FILTER_ACCEPT;
        return NodeFilter.FILTER_ACCEPT;
      }
    });
    for (var n = w.nextNode(); n; n = w.nextNode()) {
      if (n.nodeType === 3) { var t = tr(n.nodeValue); if (t !== n.nodeValue) n.nodeValue = t; continue; }
      for (var i = 0; i < TR_ATTRS.length; i++) {
        var v = n.getAttribute(TR_ATTRS[i]);
        if (v) { var tv = tr(v); if (tv !== v) n.setAttribute(TR_ATTRS[i], tv); }
      }
    }
  }
  function confirm(m) { return window.confirm(tr(m)); }   // questions asked in the chosen language too
  // For collecting the page's English text into web/lang/en.json (web/lang/extract.js).
  window.__openarcText = function (el) {
    var out = [];
    var w = document.createTreeWalker(el || document.body, NodeFilter.SHOW_ELEMENT | NodeFilter.SHOW_TEXT, {
      acceptNode: function (n) { return n.nodeType === 1 && (n.getAttribute('translate') === 'no' || n.tagName === 'SCRIPT' || n.tagName === 'STYLE' || (n.tagName === 'MAIN' && /\blogs\b/.test(n.className))) ? NodeFilter.FILTER_REJECT : NodeFilter.FILTER_ACCEPT; }
    });
    for (var n = w.nextNode(); n; n = w.nextNode()) {
      if (n.nodeType === 3) out.push(n.nodeValue.trim());
      else TR_ATTRS.forEach(function (a) { var v = n.getAttribute(a); if (v) out.push(v.trim()); });
    }
    return out.filter(function (x) { return /[A-Za-z]/.test(x); });
  };

  /* ---------------------------------------------------------------- state */
  var ents = {};          // "domain/name" -> {domain, name, state, value}
  var order = [];         // switch names in config order
  var opts = {};          // select name -> options
  // The view named by the address, and for #settings/<page> the Settings page to open.
  function viewFromHash() {
    var m = /^#settings\/(\w+)$/.exec(location.hash), p = m ? m[1] : '';
    if (own(OLDPAGES, p)) p = OLDPAGES[p];
    spage = own(SUBS, p) || SPAGES.some(function (x) { return x[0] === p; }) ? p : '';
    if (spage || location.hash === '#signin') return 'settings';
    return ({ '#settings': 'settings', '#logs': 'logs', '#customise': 'customise', '#setup': 'setup', '#help': 'help', '#history': 'history', '#loads': 'loads', '#quick': 'quick', '#steps': 'steps', '#level': 'level', '#templates': 'customise' })[location.hash] || 'home';
  }
  // Settings pages: address, icon, title (see spageName for the first).
  var SPAGES = [['van', 'list'], ['extras', 'extras', 'Extras'], ['display', 'tv', 'Display'], ['net', 'wifi', 'Connection'], ['access', 'lock', 'Access'], ['unit', 'gear', 'This unit']];
  function spageName(p) { return p[0] === 'van' ? worded('Your {van}', 'Your setup') : p[2]; }
  // The settings behind a row on one of those pages: the page it is on, icon, title, the line under
  // it there (rowNote) and its card. Each has an address of its own, such as #settings/battery.
  var SUBS = {
    loads: ['van', 'bolt', 'Loads', loadsCard],
    measure: ['loads', 'list', 'Add or measure', addCard],
    load: ['measure', 'bolt', '', itemCard],
    startover: ['loads', 'refresh', 'Start over', overCard],
    aircon: ['extras', 'aircon', 'Air conditioner', acCard],
    level: ['extras', 'level', 'Level sensor', levelCard],
    battery: ['van', 'battery', 'Battery', advCard],
    charger: ['van', 'bolt', 'Charger', advCard],
    master: ['van', 'lock', 'Master power', masterCard],
    night: ['van', 'moon', 'Night mode', advCard],
    storage: ['van', 'shield', 'Storage profile', advCard],
    look: ['display', 'palette', 'Appearance', lookCard],
    bright: ['display', 'sun', 'Brightness', brightCard],
    pages: ['display', 'list', 'Pages', pagesCard],
    chip: ['display', 'tv', 'Rotation and chip', chipCard],
    bluetooth: ['display', 'bt', 'Bluetooth', btCard],
    pairing: ['display', 'lock', 'Pairing', pairCard],
    wifi: ['net', 'wifi', 'Wi-Fi networks', wifiCard],
    phones: ['net', 'shield', 'Openarc Remote', phonesCard],
    tailscale: ['net', 'shield', 'Tailscale', vpnCard],
    diag: ['unit', 'text', 'Diagnostics', diagCard]
  };
  // Addresses of pages that are now part of another one, so links to them keep working.
  var OLDPAGES = { screen: 'display', adv: 'van' };
  var spage = '';
  var view = viewFromHash();
  var edit = {};          // input id -> text typed but not yet saved
  var adv = {};           // RedVision settings: entity id -> value changed but not applied yet
  var cust = null;        // switch customising in progress: key -> {n, i, s}
  var custTanks = [], custMoved = false;   // tank keys in page order, and whether the owner moved one
  var custBase = '';      // the switches as saved, to tell unsaved changes apart
  var pickFor = null;     // key whose icon picker is open
  var logs = [], logPaused = false;
  var ask = null;         // switch name waiting for "turn off?" confirmation
  var dimFor = null;      // the dimmable light whose dimmer panel is open
  var codeVal = '', toast = '', toastT = 0, pend = 0, root, live = false;
  var auth = null;        // sign-in state from /auth/state
  var crash = null;       // the crash report (admin only): null not loaded, false not in this firmware
  var codes = null;       // backup codes just made, shown once
  var step = 0;           // setup wizard step
  var wizAuto = false;    // wizard already opened by itself this visit
  var loadsOpen = false;  // the load split open in the battery card
  try { loadsOpen = localStorage.cvLoads === '1'; } catch (e) {}
  var dark = window.matchMedia ? window.matchMedia('(prefers-color-scheme: dark)') : null;

  function onState(d) {
    var id = d.name_id || d.id;
    if (!id || id.indexOf('/') < 0) return;
    var dom = id.slice(0, id.indexOf('/')), name = id.slice(id.indexOf('/') + 1);
    var e = ents[id] || (ents[id] = { domain: dom, name: name });
    // Settings switches are not outputs: they live on their settings pages, not the home page.
    if (dom === 'switch' && order.indexOf(name) < 0 && !/^(vpn|screen) /i.test(name) && !/^(show load split|storage profile|air conditioner control|master switch|install updates automatically)$/i.test(name)) order.push(name);
    if (dom === 'climate') {
      e.mode = d.mode; e.fan = d.fan_mode; e.preset = d.preset; e.target = parseFloat(d.target_temperature);
      if (/^air conditioner$/i.test(name) && /^(COOL|HEAT|HEAT_COOL|DRY|FAN_ONLY)$/.test(d.mode)) {
        acLast = d.mode; try { localStorage.cvAcLast = d.mode; } catch (x) {}
      }
    }
    e.state = d.state; e.value = d.value; e.uom = d.uom || e.uom;
    if (dom === 'switch' && pressing[name] && isOn(e) === pressing[name].want) settled(name, pressing[name]);
    else if (dom === 'switch' && pressed[name]) {
      if (Date.now() > pressed[name].until) delete pressed[name];
      else if (isOn(e) !== pressed[name].want) { delete pressed[name]; say(swName(name) + ' is ' + (isOn(e) ? 'on' : 'off') + ' again.'); }
    }
    // The unit sends the summary and release link only in the first full event; later events
    // carry just the new version. When the version moves on, fetch the full details again.
    if (d.current_version !== undefined) { e.cur = d.current_version; e.url = d.release_url; e.sum = d.summary; e.for = d.value; }
    else if (dom === 'update' && d.value && d.value !== e.for) {
      e.for = d.value; e.url = e.sum = '';
      fetch('/update/' + encodeURIComponent(name) + '?detail=all').then(function (r) { return r.json(); })
        .then(function (j) { if (j.current_version !== undefined) { e.cur = j.current_version; e.url = j.release_url; e.sum = j.summary; e.for = j.value; schedule(); } })
        .catch(function () {});
    }
    if (dom === 'select' && !opts[name]) {
      opts[name] = [];
      fetch('/select/' + encodeURIComponent(name) + '?detail=all').then(function (r) { return r.json(); })
        .then(function (j) { opts[name] = j.option || []; schedule(); }).catch(function () {});
    }
    if (dom === 'select' && /^page (theme|mode)$/i.test(name) || dom === 'text' && /^page title$/i.test(name) || dom === 'select' && /^fitted in$/i.test(name)) applyLook();
    schedule();
  }
  function find(rx, dom) {
    for (var k in ents) { var e = ents[k]; if (e.domain === dom && rx.test(e.name)) return e; }
    return null;
  }
  // What the unit is fitted in, as the owner chose it, and the name they gave it.
  var FITTED = { caravan: 'van', camper: 'camper', motorhome: 'motorhome', '4wd': '4WD' };
  function isFitted(s) { return own(FITTED, String(s || '').trim().toLowerCase()); }
  function fittedIn() { return (find(/^fitted in$/i, 'select') || {}).state || 'Caravan'; }
  function unitNamed() { return /^unit name$/i.test(fittedIn()); }
  // The page title until the owner sets one.
  function defTitle() { return isFitted(fittedIn()) ? fittedIn() : 'Caravan'; }
  // The name the owner gave the unit. Empty while it has none of its own.
  function ownName() { var t = (find(/^page title$/i, 'text') || {}).state || ''; return isFitted(t) ? '' : t.trim(); }
  // Wording that follows what the unit is fitted in. a: with "{van}" for van, camper, motorhome or
  // 4WD. b: for Unit name, with "{name}" where the name goes. web/lang/lang.py reads these calls, so
  // write both as plain strings. The result can hold the owner's text: escape it in HTML.
  function worded(a, b) {
    var w = unitNamed() ? '' : own(FITTED, fittedIn().toLowerCase()) ? FITTED[fittedIn().toLowerCase()] : 'unit', n = ownName();
    if (!w && (n || b.indexOf('{name}') < 0)) return b.replace(/\{name\}/g, function () { return n; });
    return a.replace(/\{van\}/g, w || 'unit');
  }
  function num(rx) {
    var e = find(rx, 'sensor');
    return e && typeof e.value === 'number' && isFinite(e.value) ? e.value : null;
  }
  function txt(rx) { var e = find(rx, 'text_sensor'); return e ? String(e.state || '') : ''; }
  function isOn(e) { return !!e && (e.value === true || e.state === 'ON'); }
  function esc(s) { return String(s).replace(/[&<>"]/g, function (c) { return { '&': '&amp;', '<': '&lt;', '>': '&gt;', '"': '&quot;' }[c]; }); }
  function fmt(v, d, u) { return v === null ? '--' : v.toFixed(d) + (u || ''); }
  // Values go in the body: a long name or layout would not fit in the address.
  function post(dom, name, action, q, signal) {
    var o = { method: 'POST', credentials: 'same-origin', signal: signal };
    if (q) { o.headers = { 'Content-Type': 'application/x-www-form-urlencoded' }; o.body = q.replace(/^\?/, ''); }
    return fetch('/' + dom + '/' + encodeURIComponent(name) + '/' + action, o).then(function (r) {
      if (!r.ok) {
        return r.json().catch(function () { return {}; }).then(function (j) {
          say(r.status === 401 ? 'Signed out. Reload the page and sign in.' : j.error || 'That did not save. Try again.');
          if (r.status === 403) loadAuth();
          throw new Error('HTTP ' + r.status);
        });
      }
      return r;
    });
  }
  // Switching an output. The tile shows the state asked for at once and pulses until the unit
  // reports it. The page sends on or off for what the tile shows, never toggle, so a tap on a
  // page that missed an update can't undo it, and taps on a pulsing tile are ignored. No report
  // in 4 seconds, or the request lost: ask the unit for that switch and show its answer. If the
  // switch changes back within 15 seconds (the output refused it, or someone else switched it), say so.
  var pressing = {};   // config name -> {want, t}
  var pressed = {};    // config name -> {want, until}: just confirmed, watch for it going back
  function shownOn(n) { return pressing[n] ? pressing[n].want : isOn(ents['switch/' + n]); }
  function swName(n) { var l = look(n, chanMap(), labels(), layout()); return l && l.name ? l.name : n; }
  function press(n, want) {
    if (pressing[n]) return;
    pressed = {};   // this press may change others (All Lights): don't report them as changed back
    freshen();
    var p = pressing[n] = { want: want };
    // Ask only once the command has gone, or a slow link could answer with the old state.
    p.t = setTimeout(function () { p.req.then(function (ask) { if (ask) confirmSw(n, p); }); }, 4000);
    // No answer in 8 seconds: stop waiting and ask the unit instead.
    var ac = window.AbortController ? new AbortController() : null, to = ac ? setTimeout(function () { ac.abort(); }, 8000) : 0;
    p.req = post('switch', n, want ? 'turn_on' : 'turn_off', '', ac ? ac.signal : undefined).then(function () { clearTimeout(to); return true; }, function (err) {
      clearTimeout(to);
      if (pressing[n] !== p) return false;
      clearTimeout(p.t);
      if (/^HTTP /.test(err && err.message)) { delete pressing[n]; schedule(); }   // post() has said why
      else confirmSw(n, p);   // lost on the way: it may have switched, so ask
      return false;
    });
    schedule();
  }
  function settled(n, p) {
    clearTimeout(p.t); delete pressing[n];
    pressed[n] = { want: p.want, until: Date.now() + 15000 };
  }
  function confirmSw(n, p) {
    var ac = window.AbortController ? new AbortController() : null, to = ac ? setTimeout(function () { ac.abort(); }, 5000) : 0;
    fetch('/switch/' + encodeURIComponent(n), { cache: 'no-store', credentials: 'same-origin', signal: ac ? ac.signal : undefined })
      .then(function (r) { if (!r.ok) throw new Error('HTTP ' + r.status); return r.json(); })
      .then(function (j) {
        clearTimeout(to);
        if (pressing[n] !== p) return;
        var e = ents['switch/' + n];
        if (e && typeof j.value === 'boolean') { e.state = j.state; e.value = j.value; }
        if (e && isOn(e) === p.want) settled(n, p);
        else { delete pressing[n]; say(swName(n) + ' did not switch. Try again.'); }
        schedule();
      })
      .catch(function () {
        clearTimeout(to);
        if (pressing[n] === p) { delete pressing[n]; say('No answer from the unit. Check the connection.'); schedule(); }
      });
  }
  function bytes(t) { return unescape(encodeURIComponent(t)).length; }   // UTF-8 length, as the unit counts
  function say(m) {
    toast = m; clearTimeout(toastT);
    toastT = setTimeout(function () { toast = ''; schedule(); }, 4000);
    schedule();
  }
  function linkOk() { return /stream/i.test(txt(/link status/i)); }

  /* ------------------------------------------------- names, icons, layout */
  function parsePairs(s, sep) {   // "a=b<sep>c=d" -> {a: b, c: d}
    var o = {};
    String(s || '').split(sep).forEach(function (p) {
      var i = p.indexOf('=');
      if (i > 0) o[p.slice(0, i).trim()] = p.slice(i + 1).trim();
    });
    return o;
  }
  // config name -> "48.15"; a trailing "!" marks an option that isn't always fitted (starts hidden).
  var optionalNow = {};
  function chanMap() {
    var m = parsePairs(txt(/^channel map$/i), ';');
    optionalNow = {};
    delete m['Master Switch'];   // Home Assistant's own; the page's is masterLook()
    delete m['Install Updates Automatically'];   // a setting: autoUpdRow()
    for (var k in m) if (/!$/.test(m[k])) { m[k] = m[k].slice(0, -1); optionalNow[m[k]] = true; }
    return m;
  }
  // Outputs RedVision's Master Switch holds off, as "48.16" -> true.
  function locked() {
    var o = {};
    txt(/^locked outputs$/i).split(/\s+/).forEach(function (k) { if (/^\d+\.\d+$/.test(k)) o[k] = true; });
    return o;
  }
  // Is this switch locked? All Lights is when every light in it is.
  function isLocked(cfg) {
    var l = locked(), k = chanMap()[cfg], have = vanKeys();
    var g = /^all lights$/i.test(cfg) ? groupKeys().filter(function (x) { return have[x]; }) : k ? [k] : [];
    return g.length > 0 && g.every(function (x) { return l[x]; });
  }
  function sayLocked() { say('Locked by Master Switch. To unlock, press the power button on the display twice.'); }
  function fixed() {                                                        // "48.12" -> true
    var o = {};
    txt(/^fixed channels$/i).split(/\s+/).forEach(function (k) { if (/^\d+\.\d+$/.test(k)) o[k] = true; });
    return o;
  }
  function labels() { return parsePairs(txt(/^switch names$/i), '; '); }     // "48.15" -> RedVision name
  function layout() {                                                       // "48.15" -> {n, i, s, o, p, d}
    var all = '', o = {};
    for (var i = 1; i <= 4; i++) { var t = find(new RegExp('^page layout ' + i + '$', 'i'), 'text'); if (t && t.state) all += (all ? '|' : '') + t.state; }
    all.split('|').forEach(function (e) {
      var f = e.split('~');
      if (f.length >= 4 && f[0]) o[f[0]] = { n: f[1], i: f[2], s: f[3] === '0' ? false : f[3] === '1' ? true : undefined, o: f[4] === 'o', p: /^\d+$/.test(f[5] || '') ? +f[5] : undefined, d: f[6] === 'd' };
    });
    return o;
  }
  // What one switch (or tank) looks like on the page: config name -> {key, name, icon, shown}.
  function look(n, map, lab, lay) {
    var key = map[n] || '', l = lay[key] || {}, rv = lab[key];
    var auto = rv && !GENERIC.test(rv) ? rv : n;
    var name = l.n || auto;
    var fx = !!(key && fixedNow[key]), opt = !!(key && (optionalNow[key] || l.o));
    return { key: key, cfg: n, auto: auto, name: name, icon: l.i || guess(name), fixed: fx, optional: opt, dim: !!l.d,
      shown: l.s !== undefined ? l.s : !(fx || opt) };
  }
  // Master power on the home page: like any other switch, but hidden until an admin shows it. Kept in
  // the page layout under "master".
  function masterLook(lay) {
    var l = (lay || layout()).master || {};
    return { name: l.n || 'Master power', icon: l.i || 'power', shown: l.s === true };
  }
  function masterPart(lay) {   // its layout entry as saved, for whatever rewrites the layout
    var l = lay.master;
    return l && (l.n || l.i || l.s) ? [layPart('master', l.n || '', l.i || '', l.s ? 1 : '')] : [];
  }
  function guess(n) {
    var r = [[/^all /i, 'group'], [/ceiling/i, 'ceiling'], [/reading/i, 'lamp'], [/bed/i, 'bed'], [/kitchen/i, 'kitchen'],
      [/lounge|sofa/i, 'sofa'], [/toilet power/i, 'socket'], [/toilet|bathroom|ensuite/i, 'toilet'], [/awning/i, 'awning'],
      [/strip|led/i, 'strip'], [/spot|external|outside|flood/i, 'spot'], [/tunnel/i, 'tunnel'], [/entrance|door|step/i, 'door'],
      [/light|lamp/i, 'light'], [/fan|exhaust/i, 'fan'], [/air ?con/i, 'aircon'], [/pump/i, 'pump'], [/tank|water/i, 'water'],
      [/shower/i, 'shower'], [/hot water|boiler|heater/i, 'boiler'], [/fridge|freezer/i, 'fridge'], [/inverter/i, 'bolt'],
      [/socket|power point|gpo|240/i, 'socket'], [/apple|tv/i, /apple/i.test(n) ? 'apple' : 'tv'], [/radio|stereo/i, 'radio'],
      [/speaker|audio/i, 'speaker'], [/gps|odometer|tracker/i, 'gps'], [/starlink|satellite|dish/i, 'sat'], [/router|wifi|modem/i, 'router'],
      [/compressor|air bag|airbag|tyre/i, 'air'], [/coffee/i, 'coffee']];
    for (var i = 0; i < r.length; i++) if (r[i][0].test(n)) return r[i][1];
    return 'power';
  }
  function group(n) {
    if (/light|lamp|led|awning/i.test(n)) return 'Lights';
    if (/pump|water|tank|shower/i.test(n)) return 'Water';
    return 'Power and devices';
  }
  var fixedNow = {};
  function allSwitches() {
    var map = chanMap(), lab = labels(), lay = layout();
    fixedNow = fixed();
    // A pump output RedVision names after its tank ("Water Tank 1") reads as "Water Tank 1 Pump".
    var tanks = {};
    for (var k in ents) { var e = ents[k]; if (e.domain === 'sensor' && e.uom === '%' && map[e.name]) tanks[(lab[map[e.name]] || e.name).toLowerCase()] = 1; }
    var grp = groupKeys();
    return order.map(function (n) {
      var x = look(n, map, lab, lay);
      if (/^all lights$/i.test(n) && !x.key && find(/^all lights group$/i, 'text') && !grp.length) x.shown = false;
      if (tanks[x.auto.toLowerCase()]) { if (x.name === x.auto) x.name += ' Pump'; x.auto += ' Pump'; if (x.icon === guess(x.auto.replace(/ Pump$/, ''))) x.icon = 'pump'; }
      return x;
    });
  }

  /* -------------------------------------------------------- van templates */
  // Templates that come with the page (filled in from templates/ by the release build), and the
  // project's list on GitHub, read live so a template added there shows without a new release.
  // A template only changes the page layout and the All Lights group: the unit finds the switches
  // and tanks itself.
  var BUILTIN = [];   // filled in from templates/ by the release build
  var TEMPLATES_URL = 'https://raw.githubusercontent.com/shanelord01/caravan-openarc-esphome/caravan/templates/';
  var tpls = null, tplsOnline = false, tplsLoading = false, tplMsg = '';
  function groupKeys() {
    var g = find(/^all lights group$/i, 'text');
    return g && g.state ? String(g.state).split(/[\s,;]+/).filter(function (k) { return /^\d+\.\d+$/.test(k); }) : [];
  }
  function vanKeys() {                                    // outputs this van has, as "48.15"
    var m = chanMap(), o = {};
    for (var k in m) o[m[k]] = true;
    return o;
  }
  function isObj(o) { return !!o && typeof o === 'object' && !Array.isArray(o); }
  function okTemplate(t) {
    return isObj(t) && t.format === 1 && typeof t.name === 'string' && !!t.name.trim() && okName(t.name) &&
      (t.about === undefined || typeof t.about === 'string') &&
      (t.match === undefined || Array.isArray(t.match)) &&
      (t.outputs === undefined || isObj(t.outputs)) &&
      (t.groups === undefined || isObj(t.groups) && (t.groups['All Lights'] === undefined || Array.isArray(t.groups['All Lights']))) &&
      (t.brand === undefined || typeof t.brand === 'string') && (t.version === undefined || typeof t.version === 'number');
  }
  // A name must come back unchanged from the "Name vN" kept on the unit: short, no ~ or |, not
  // "None", and not ending in what looks like a version.
  function okName(n) { return n === clean(n, 52) && !/^none$/i.test(n) && !/\sv\d+$/i.test(n); }
  function brandOf(t) { return t.brand || t.name; }
  function verOf(t) { return t.version > 0 ? Math.floor(t.version) : 1; }
  // The "Van Template" text holds the name and version in use, like "Zone RV v2" ("None" for no template).
  function curTpl() {
    var s = String((find(/^van template$/i, 'text') || {}).state || ''), m = s.match(/^(.*) v(\d+)$/);
    return m ? { name: m[1], v: +m[2] } : { name: s, v: 1 };
  }
  function tplLabel(t) {   // fits the unit's 64-byte text
    var n = clean(t.name, 52), v = ' v' + verOf(t);
    while (n && bytes(n + v) > 64) n = clean(n.slice(0, -1), 52);
    return n + v;
  }
  function newerTpl() {   // the template in use, when the list has a newer version of it
    var c = curTpl();
    return (tpls || []).filter(function (t) { return t.name === c.name && verOf(t) > c.v; })[0] || null;
  }
  function tplOrder(a, b) { return (fits(b) ? 1 : 0) - (fits(a) ? 1 : 0) || a.name.localeCompare(b.name); }   // matches first, then by name
  function fits(t) {
    var have = vanKeys(), m = t.match || [];
    return m.length > 0 && m.every(function (k) { return have[k]; });
  }
  function loadTemplates() {
    if (tplsLoading) return;
    tplsLoading = true;
    var byId = {};
    BUILTIN.forEach(function (t) { if (okTemplate(t)) byId[t.id || t.name] = t; });
    tpls = Object.keys(byId).map(function (k) { return byId[k]; });
    fetch(TEMPLATES_URL + 'index.json', { cache: 'no-store' }).then(function (r) { return r.json(); })
      .then(function (ix) {
        return Promise.all((ix.templates || []).map(function (e) {
          return fetch(TEMPLATES_URL + String(e.file).split('/').map(encodeURIComponent).join('/'), { cache: 'no-store' }).then(function (r) { return r.json(); }).catch(function () { return null; });
        }));
      })
      .then(function (list) {
        list.forEach(function (t) { if (okTemplate(t)) byId[t.id || t.name] = t; });
        tpls = Object.keys(byId).map(function (k) { return byId[k]; });
        tplsOnline = true;
      })
      .catch(function () { tplsOnline = false; })
      .then(function () { tplsLoading = false; schedule(); });
  }
  // Page layout entries ("48.15~name~icon~shown~option") into the four "Page Layout" texts.
  function packLayout(parts) {
    var slots = ['', '', '', ''], si = 0;
    for (var i = 0; i < parts.length; i++) {
      while (si < 4 && (slots[si] ? bytes(slots[si]) + 1 : 0) + bytes(parts[i]) > 250) si++;
      if (si >= 4) return null;
      slots[si] += (slots[si] ? '|' : '') + parts[i];
    }
    return slots;
  }
  function writeLayout(parts) {
    var slots = packLayout(parts);
    if (!slots) return Promise.reject(new Error('full'));
    var jobs = [];
    for (var j = 1; j <= 4; j++) {
      var t = find(new RegExp('^page layout ' + j + '$', 'i'), 'text');
      if (t) jobs.push(post('text', t.name, 'set', '?value=' + encodeURIComponent(slots[j - 1])));
    }
    return jobs.length ? Promise.all(jobs) : Promise.reject(new Error('none'));
  }
  function setText(rx, v) {
    var t = find(rx, 'text');
    return t ? post('text', t.name, 'set', '?value=' + encodeURIComponent(v)) : Promise.resolve();
  }
  function clean(v, max) {   // never leaves half of an emoji, which the unit's URL encoding rejects
    var s = String(v || '').replace(/[~|]/g, '').replace(/[\uD800-\uDBFF](?![\uDC00-\uDFFF])|(^|[^\uD800-\uDBFF])[\uDC00-\uDFFF]/g, '$1').trim().slice(0, max);
    return /[\uD800-\uDBFF]$/.test(s) ? s.slice(0, -1) : s;
  }
  function keyList(keys) {   // output keys joined, up to the unit's 250 bytes, never cutting one in half
    var out = '';
    keys.forEach(function (k) { if (/^\d+\.\d+$/.test(k) && (out ? out.length + 1 : 0) + k.length <= 250) out += (out ? ' ' : '') + k; });
    return out;
  }
  // Asks first, naming what All Lights will switch: a template file comes from someone else.
  function confirmTemplate(t) {
    var lab = labels(), have = vanKeys();
    var g = ((t.groups || {})['All Lights'] || []).filter(function (k) { return have[k]; })
      .map(function (k) { return lab[k] || k; });   // RedVision's own names: a template could call a fridge a light
    var odd = g.filter(function (n) { return !/light|lamp|led|strip|spot|flood|awning|ceiling|reading/i.test(n); });
    if (confirm('Use the ' + t.name + ' template?\n\nIt replaces names and icons changed on this page. You can put it back afterwards.\n\n' + unsavedNote() +
      (g.length ? 'All Lights will switch: ' + g.join(', ') + '.' : 'All Lights will switch nothing.') +
      (odd.length ? '\n\nCheck this: ' + odd.join(', ') + (odd.length > 1 ? ' do not look like lights.' : ' does not look like a light.') : '') +
      dimNote(t))) applyTemplate(t);
  }
  function dimNote(t) {
    var dt = find(/^dimmable lights$/i, 'text');
    if (!tplDims(t) || !dt) return '';
    var dk = tplDimKeys(t), lab = labels();
    if (String(dt.state || '') === dk) return '';
    var n = dk ? dk.split(' ').map(function (k) { return lab[k] || k; }) : [];
    return '\n\n' + (n.length ? 'Lights that dim: ' + n.join(', ') + '.' : 'No lights will dim.') + ' The unit restarts to apply this.';
  }
  // Everything a template changes, so it can be put back: the four page layout texts, All Lights,
  // the template name and the dimmable lights. Kept on this device until the owner says it works, or puts it back.
  // Dimmable lights goes last: a change to it restarts the unit.
  var TPL_TEXTS = [/^page layout 1$/i, /^page layout 2$/i, /^page layout 3$/i, /^page layout 4$/i, /^all lights group$/i, /^van template$/i, /^dimmable lights$/i];
  var tplUndo = null;
  try { tplUndo = JSON.parse(localStorage.cvTplUndo || 'null'); } catch (e) {}
  function setUndo(u) {
    tplUndo = u;
    try { if (u) localStorage.cvTplUndo = JSON.stringify(u); else delete localStorage.cvTplUndo; } catch (e) {}
    schedule();
  }
  function unitId() { return txt(/display mac/i); }
  // The note is offered only on the unit it was made on, and only while the unit still holds what
  // was written: once anything changes it (another phone, Customise switches), putting back would
  // undo that too, so the note goes.
  function undoLive() {
    if (!tplUndo || !find(/^van template$/i, 'text')) return false;
    if ((tplUndo.unit || '') !== unitId()) return false;
    if (tplUndo.failed || !tplUndo.wrote) return true;
    var now = tplSnap();
    return tplUndo.wrote.every(function (v, i) { return v === null || v === undefined || now[i] === null || now[i] === v; });
  }
  function tplSnap() { return TPL_TEXTS.map(function (rx) { var t = find(rx, 'text'); return t ? String(t.state || '') : null; }); }
  function tplWrite(vals) {   // one at a time, stopping at the first that fails
    var p = Promise.resolve();
    TPL_TEXTS.forEach(function (rx, i) { if (vals[i] !== null && vals[i] !== undefined) p = p.then(function () { return setText(rx, vals[i]); }); });
    return p;
  }
  // Writes a template's values. Any failure puts back what was there; on success the page asks
  // whether it works, until the owner keeps it or puts it back.
  function changeTemplate(label, vals, done) {
    if (!find(/^page layout 1$/i, 'text') || !find(/^van template$/i, 'text')) { say('This firmware can\'t keep page settings. Update it first.'); return Promise.resolve(); }
    var snap = tplSnap(), prev = undoLive() ? tplUndo.prev.slice() : snap, unit = unitId();
    for (var i = prev.length; i < snap.length; i++) prev[i] = snap[i];   // a record from an older page has fewer texts
    return tplWrite(vals).then(function () { cust = null; setUndo({ prev: prev, name: label, unit: unit, wrote: vals }); say(done); },
      function () {
        return tplWrite(prev).then(function () { cust = null; setUndo(null); say('That did not save, so the page was put back how it was.'); },
          function () { setUndo({ prev: prev, name: label, unit: unit, failed: true }); say('That did not save. Tap Put it back to try again.'); });
      });
  }
  function undoTemplate() {
    if (!undoLive()) { setUndo(null); return; }
    var dt = find(/^dimmable lights$/i, 'text'), dv = tplUndo.prev[6], rs = !!dt && typeof dv === 'string' && String(dt.state || '') !== dv;
    tplWrite(tplUndo.prev).then(function () { cust = null; setUndo(null); say('Put back how it was.' + (rs ? ' The unit restarts to apply the dimming.' : '')); },
      function () { say('Could not put it back. Check the connection and try again.'); });
  }
  // On the home page, which has no settings: it only links to them, and they need the admin.
  function homeNotes() {
    return undoLive() ? '<div class="note">' + (tplUndo.failed ? 'The template did not save fully.' : 'The template changed.') + ' <button class="lnk" data-act="view" data-n="settings/van">Check it in Settings</button></div>' : '';
  }
  function undoNote() {
    if (!undoLive()) return '';
    return '<div class="note tchk">' + (tplUndo.failed ? '<b>The template did not save fully.</b> Tap Put it back, then try again.' :
      '<b>Now using ' + esc(tplUndo.name === 'None' ? 'the names from RedVision' : 'the ' + tplUndo.name + ' template') + '. Working as intended?</b> ' +
      'Check the names and icons, and that All Lights switches only lights.') +
      '<div class="row">' + (tplUndo.failed ? '' : '<button class="b" data-act="tplkeep">Yes, keep it</button>') +
      '<button class="b" data-act="tplundo">Put it back</button></div></div>';
  }
  // A template sets tank order and dimming only if it has them: without, the van keeps its own.
  function tplDims(t) {
    var o = t.outputs || {};
    return Object.keys(chanMap()).length > 0 && Object.keys(o).some(function (k) { return isObj(o[k]) && o[k].dim === true; });
  }
  function tplOrders(t) { var o = t.outputs || {}; return Object.keys(o).some(function (k) { return isObj(o[k]) && o[k].order !== undefined; }); }
  function okOrder(v) { return typeof v === 'number' && v >= 1 && v <= 99 && Math.floor(v) === v ? v : ''; }
  function cfgOf(k) { var m = chanMap(); for (var c in m) if (m[c] === k) return c; return ''; }
  // The dimmable lights a template sets, that this unit can dim: "48.16 48.17".
  function tplDimKeys(t) {
    var o = t.outputs || {};
    return keyList(Object.keys(o).filter(function (k) { return /^\d+\.\d+$/.test(k) && isObj(o[k]) && o[k].dim === true && canDim(cfgOf(k)); }).sort());
  }
  // One layout entry: key~name~icon~shown~option, then ~order and ~d when set.
  function layPart(k, nm, ic0, sh, opt, pos, dm) {
    return k + '~' + nm + '~' + ic0 + '~' + sh + '~' + (opt ? 'o' : '') + (pos || dm ? '~' + (pos || '') : '') + (dm ? '~d' : '');
  }
  function applyTemplate(t) {
    var parts = [], outs = t.outputs || {}, cur = layout(), dims = tplDims(t), ords = tplOrders(t), dk = dims ? tplDimKeys(t) : null, seen = {};
    var dset = {};
    (dk || '').split(' ').forEach(function (k) { if (k) dset[k] = true; });
    Object.keys(outs).forEach(function (k) {
      if (!/^\d+\.\d+$/.test(k)) return;
      seen[k] = true;
      var o = isObj(outs[k]) ? outs[k] : {}, ic0 = PICK.indexOf(o.icon) >= 0 ? o.icon : '';
      var sh = o.hidden === true ? (o.option ? '' : 0) : o.hidden === false ? 1 : '';
      var pos = ords ? okOrder(o.order) : cur[k] && cur[k].p || '', dm = dims ? !!dset[k] : !!(cur[k] && cur[k].d);
      parts.push(layPart(k, clean(o.name, 24), ic0, sh, o.option, pos, dm));
    });
    Object.keys(cur).forEach(function (k) {   // the van's own order and dimming, for outputs the template leaves out
      var pos = ords ? '' : cur[k].p || '', dm = dims ? !!dset[k] : !!cur[k].d;
      if (!seen[k] && (pos || dm)) parts.push(layPart(k, '', '', '', false, pos, dm));
    });
    parts = parts.concat(masterPart(cur));   // a template never shows or hides master power
    var g = keyList((t.groups || {})['All Lights'] || []);
    var slots = packLayout(parts);
    if (!slots) { say('That template is too big to fit.'); return Promise.resolve(); }
    var dt = find(/^dimmable lights$/i, 'text'), restart = dk !== null && !!dt && String(dt.state || '') !== dk;
    return changeTemplate(t.name, slots.concat([g, tplLabel(t), dt ? dk : null]),
      'Using the ' + t.name + ' template.' + (restart ? ' The unit restarts to apply the dimming.' : ''));
  }
  // No template: names from RedVision, and All Lights takes the inside lights it can recognise.
  function noTemplate() {
    var lab = labels(), have = vanKeys(), g = [];
    Object.keys(have).forEach(function (k) {
      var n = lab[k] || '';
      if (/light|lamp/i.test(n) && !/master|external|outside|spot|flood|awning|strip|tunnel|step/i.test(n)) g.push(k);
    });
    var cur = layout(), parts = [];
    Object.keys(cur).forEach(function (k) { if (cur[k].p || cur[k].d) parts.push(layPart(k, '', '', '', false, cur[k].p || '', cur[k].d)); });
    var slots = packLayout(parts.concat(masterPart(cur))) || ['', '', '', ''];
    return changeTemplate('None', slots.concat([keyList(g), 'None', null]), 'Using the names from RedVision.');
  }
  function exportTemplate() {
    var lay = layout(), lab = labels(), have = vanKeys(), outs = {}, names = {};
    Object.keys(have).sort().forEach(function (k) {
      var l = lay[k] || {}, o = {}, opt = l.o || optionalNow[k];
      if (lab[k]) names[k] = lab[k];
      if (l.n) o.name = l.n;
      if (l.i) o.icon = l.i;
      // An option starts hidden on other vans, whether or not this van shows it.
      if (opt || l.s === false) o.hidden = true; else if (l.s === true) o.hidden = false;
      if (opt) o.option = true;
      if (l.p) o.order = l.p;
      if (l.d) o.dim = true;
      if (Object.keys(o).length) outs[k] = o;
    });
    var title = (find(/^page title$/i, 'text') || {}).state || 'My setup';
    var t = { format: 1, id: String(title).toLowerCase().replace(/[^a-z0-9]+/g, '-').replace(/^-|-$/g, '') || 'my-setup',
      name: title, brand: 'Brand', status: 'community', version: 1, about: 'Brand, model and year this came from.',
      match: Object.keys(have).filter(function (k) { return !(lay[k] && lay[k].o) && !optionalNow[k]; }).sort(),
      outputs: outs, groups: { 'All Lights': groupKeys() }, redvision: names };
    var a = document.createElement('a');
    a.href = URL.createObjectURL(new Blob([JSON.stringify(t, null, 2) + '\n'], { type: 'application/json' }));
    a.download = t.id + '.json';
    document.body.appendChild(a); a.click(); a.remove();
    say('Saved ' + t.id + '.json');
  }
  // One file input, kept outside the page that is redrawn, so the chosen file is never lost.
  var picker = null;
  function filePicker() {
    if (!picker) {
      picker = document.createElement('input');
      picker.type = 'file'; picker.accept = '.json,application/json'; picker.style.display = 'none';
      picker.addEventListener('change', function () { if (picker.files && picker.files[0]) importTemplate(picker.files[0]); picker.value = ''; });
      document.body.appendChild(picker);
    }
    return picker;
  }
  function importTemplate(file) {
    var r = new FileReader();
    r.onload = function () {
      var t = null;
      try { t = JSON.parse(r.result); } catch (e) {}
      if (!okTemplate(t)) { say('That file isn\'t an Openarc template.'); return; }
      confirmTemplate(t);
    };
    r.readAsText(file);
  }
  // The template chooser, for the setup and the Switches page.
  // Template list parts, shared by the Templates page and the setup.
  var tplQ = '', tplOpenB = {}, wizTplAll = false;
  function tplOpt(t, inFit) {   // inFit: listed under "Matches your van" or the like, so it needn't say so
    var cur = curTpl().name, nw = newerTpl(), tags = [fits(t) && inFit !== true ? worded('matches your {van}', 'matches your setup') : '', nw === t ? 'newer version' : ''].filter(Boolean);
    return '<button class="opt' + (cur === t.name ? ' sel' : '') + '" data-act="tpluse" data-n="' + esc(t.id || t.name) + '" data-q="' +
      esc((t.name + ' ' + brandOf(t) + ' ' + (t.about || '')).toLowerCase()) + '"><b>' + esc(t.name) + (tags.length ? ' (' + tags.join(', ') + ')' : '') +
      '</b><span>' + esc(t.about || '') + (t.status === 'community' ? ' Shared by an owner.' : '') + '</span></button>';
  }
  function tplNoneOpt() {
    return '<button class="opt' + (curTpl().name === 'None' ? ' sel' : '') + '" data-act="tplnone"><b>No template</b><span>Use the names from RedVision.</span></button>';
  }
  function tplHit(t, q) { return !q || (t.name + ' ' + brandOf(t) + ' ' + (t.about || '')).toLowerCase().indexOf(q) >= 0; }
  // Search, then one row per brand that opens to show its templates. Typing filters the list in
  // place (the page is not redrawn while a box has focus), and the same filter applies on redraw.
  function tplBrowse(list) {
    var q = tplQ.trim().toLowerCase(), brands = [], any = false;
    list.forEach(function (t) { if (brands.indexOf(brandOf(t)) < 0) brands.push(brandOf(t)); });
    brands.sort(function (a, b) { return a.localeCompare(b); });
    var h = '<input id="tplq" type="search" autocomplete="off" placeholder="Search brand or model" value="' + esc(tplQ) + '">';
    brands.forEach(function (b) {
      var items = list.filter(function (t) { return brandOf(t) === b; }), hits = items.filter(function (t) { return tplHit(t, q); });
      if (hits.length) any = true;
      h += '<div class="tbg" data-b="' + esc(b) + '"' + (q && !hits.length ? ' hidden' : '') + '>' +
        '<button class="tbh' + ((q ? hits.length : tplOpenB[b]) ? ' open' : '') + '" data-act="tplbrand" data-n="' + esc(b) + '"><b>' + esc(b) + '</b><span>' + items.length + (items.length === 1 ? ' template' : ' templates') + '</span></button>' +
        '<div class="tbl"' + (q ? (hits.length ? '' : ' hidden') : (tplOpenB[b] ? '' : ' hidden')) + '>' +
        items.map(function (t) { return tplOpt(t).replace('<button class="opt', tplHit(t, q) ? '<button class="opt' : '<button hidden class="opt'); }).join('') + '</div></div>';
    });
    h += '<p class="mut" id="tplnm"' + (q && !any ? '' : ' hidden') + '>No templates match. Ask for one in the project\'s Discussions.</p>';
    if (tplsLoading) h += '<p class="mut wait">Looking for templates online...</p>';
    else if (!tplsOnline) h += '<p class="mut">Couldn\'t reach the online list. Showing the templates built in.</p>';
    return h;
  }
  function filterTpl() {
    var q = tplQ.trim().toLowerCase(), any = false;
    [].forEach.call(document.querySelectorAll('.tbg'), function (g) {
      var hit = false;
      [].forEach.call(g.querySelectorAll('.opt'), function (o) { var m = !q || (o.getAttribute('data-q') || '').indexOf(q) >= 0; o.hidden = !m; if (m) hit = true; });
      if (hit) any = true;
      g.hidden = !!q && !hit;
      g.querySelector('.tbl').hidden = q ? !hit : !tplOpenB[g.getAttribute('data-b')];
      g.querySelector('.tbh').classList.toggle('open', !g.querySelector('.tbl').hidden);
    });
    var nm = document.getElementById('tplnm');
    if (nm) nm.hidden = !q || any;
  }
  function tplFiles() {
    return '<div class="row"><button class="b" data-act="tplload">Load from a file</button>' +
      '<button class="b" data-act="tplsave">Save as a file</button></div>';
  }
  // The template part of the Switches page: what is in use, the templates that match this van,
  // and every brand a tap away. Choose a template first, then adjust the switches below it.
  var custTplAll = false;
  function tplSection() {
    if (!tpls) loadTemplates();
    var c = curTpl().name, nw = newerTpl(), list = (tpls || []).slice().sort(tplOrder), fit = list.filter(fits);
    var h = '<section class="glass card"><h3>' + ic('star', 20) + '<span>Template</span>' + tip('Sets the names and icons for your model. You can undo it.') + '</h3>' + undoNote() +
      '<p class="mut">' + (!c ? 'No template chosen yet.' : c === 'None' ? 'Using the names from RedVision.' : 'Using the <b>' + esc(c) + '</b> template.') + '</p>' +
      (nw ? '<p class="okt">A newer version of the ' + esc(nw.name) + ' template is available.</p><button class="b wide acc" data-act="tpluse" data-n="' + esc(nw.id || nw.name) + '">Use the newer version</button>' : '');
    h += '<p class="lab">' + (fit.length ? worded('Matches your {van}', 'Matches your setup') : tplsLoading ? 'Looking for templates online...' : worded('No template matches your {van} yet', 'No template matches your setup yet')) + '</p>' +
      fit.map(function (t) { return tplOpt(t, true); }).join('') + tplNoneOpt();
    if (custTplAll || tplQ) h += '<p class="lab tbr">All templates</p>' + tplBrowse(list);
    else if (list.length > fit.length) h += '<button class="b wide" data-act="tplall" data-n="cust">See all templates (' + list.length + ')</button>';
    return h + '</section>';
  }
  // The short version for the setup: the templates that match, with the rest a tap away.
  function tplWizard() {
    if (!tpls) loadTemplates();
    var list = (tpls || []).slice().sort(tplOrder), fit = list.filter(fits);
    var h = undoNote() + '<p class="lab">' + (fit.length ? worded('Pick your {van}\'s template', 'Pick your template') : worded('No template matches your {van} yet', 'No template matches your setup yet')) + '</p>' + fit.map(function (t) { return tplOpt(t, true); }).join('') + tplNoneOpt();
    if (wizTplAll) h += '<p class="lab tbr">All templates</p>' + tplBrowse(list);
    else if (list.length > fit.length) h += '<button class="b wide" data-act="tplall">See all templates (' + list.length + ')</button>';
    else if (tplsLoading) h += '<p class="mut wait">Looking for templates online...</p>';
    return h + '<div class="row"><button class="b" data-act="tplload">Load from a file</button></div>';
  }

  /* -------------------------------------------------------------- theming */
  function applyLook() {
    var th = find(/^page theme$/i, 'select'), md = find(/^page mode$/i, 'select');
    var saved = {};
    try { saved = { t: localStorage.cvTheme, m: localStorage.cvMode }; } catch (e) {}
    var theme = th && th.state ? String(th.state).toLowerCase() : (saved.t || 'summer');
    var mode = md && md.state ? String(md.state).toLowerCase() : (saved.m || 'system');
    if (!THEMES[theme]) theme = 'autumn';
    var tone = mode === 'light' || mode === 'dark' ? mode : (dark && dark.matches ? 'dark' : 'light');
    var h = document.documentElement;
    h.setAttribute('data-theme', theme); h.setAttribute('data-tone', tone);
    try { localStorage.cvTheme = theme; localStorage.cvMode = mode; } catch (e) {}
    var t = find(/^page title$/i, 'text');
    document.title = t && t.state ? t.state : defTitle();
    try { localStorage.cvTitle = document.title; } catch (e) {}   // for the sign-in page
    appIcon();
  }
  var iconFor = '';
  function appIcon() {
    var t = title(), acc = getComputedStyle(document.documentElement).getPropertyValue('--acc').trim() || '#d98a1f';
    if (iconFor === t + acc) return;
    iconFor = t + acc;
    try {
      var c = document.createElement('canvas'); c.width = c.height = 180;
      var g = c.getContext('2d'); g.fillStyle = acc; g.fillRect(0, 0, 180, 180);
      g.translate(30, 30); g.scale(5, 5); g.fillStyle = '#fff'; g.fill(new Path2D(P.light));
      var png = c.toDataURL('image/png');
      var set = function (sel, make) { var el = document.head.querySelector(sel); if (!el) { el = make(); document.head.appendChild(el); } return el; };
      set('link[rel=apple-touch-icon]', function () { var l = document.createElement('link'); l.rel = 'apple-touch-icon'; return l; }).href = png;
      set('meta[name=apple-mobile-web-app-capable]', function () { var m = document.createElement('meta'); m.name = 'apple-mobile-web-app-capable'; return m; }).content = 'yes';
      set('meta[name=apple-mobile-web-app-title]', function () { var m = document.createElement('meta'); m.name = 'apple-mobile-web-app-title'; return m; }).content = t;
      var man = { name: t, short_name: t, start_url: location.origin + '/', display: 'standalone', background_color: acc, theme_color: acc,
        icons: [{ src: png, sizes: '180x180', type: 'image/png' }] };
      set('link[rel=manifest]', function () { var l = document.createElement('link'); l.rel = 'manifest'; return l; }).href =
        URL.createObjectURL(new Blob([JSON.stringify(man)], { type: 'application/manifest+json' }));
    } catch (e) {}
  }
  function title() { var t = find(/^page title$/i, 'text'); return t && t.state ? t.state : defTitle(); }

  /* ----------------------------------------------------------------- home */
  function header() {
    var ok = linkOk();
    return '<header><div class="hd"><h1>' + esc(title()) + '</h1>' +
      '<span class="chip ' + (ok ? 'ok' : '') + '"><i></i>' + (ok ? 'Connected' : (live ? 'Not connected' : 'Loading')) + '</span></div>' +
      '<button class="orb" data-act="view" data-n="settings" aria-label="Settings">' + ic('gear', 22) + '</button></header>';
  }
  function capsules(sw) {
    var c = [];
    var soc = num(/state of charge|battery so[ch]/i), cur = num(/^battery current$/i);
    if (calibrating()) c.push(['battery', 'Battery calibrating', '']);
    else if (soc !== null) c.push([cur !== null && cur > 0.3 ? 'bolt' : 'battery', Math.round(soc) + '%' + (cur !== null && cur > 0.3 ? ' charging' : ''), soc <= 25 ? 'warn' : '']);
    [['Mains', /mains connected|ac input active/i, 'plug'], ['Vehicle', /car charging|dc input active/i, 'car'], ['Solar', /solar charging|solar input active/i, 'sun']]
      .forEach(function (s) { if (isOn(find(s[1], 'binary_sensor'))) c.push([s[2], s[0], 'on src-' + (s[2] === 'car' ? 'car' : s[0].toLowerCase())]); });
    var lights = sw.filter(function (x) { return x.shown && !/^all /i.test(x.cfg) && group(x.name) === 'Lights' && shownOn(x.cfg); }).length;
    if (lights) c.push(['light', lights + (lights === 1 ? ' light on' : ' lights on'), 'on']);
    sw.forEach(function (x) { if (x.shown && /pump/i.test(x.name) && shownOn(x.cfg)) c.push(['pump', x.name + ' on', 'on']); });
    tankList().forEach(function (t) { if (t.warn) c.push([t.grey ? 'grey' : 'water', t.name + (t.grey ? ' nearly full' : ' low'), 'warn']); });
    if (isOn(find(/^display busy$/i, 'binary_sensor')) && !linkOk()) c.push(['bt', 'Phone app connected', '']);
    var mp = txt(/^master power$/i);
    // Only while it locks something: a van may not use the Master Switch.
    if (Object.keys(locked()).length) c.push(['lock', /partly/i.test(mp) ? 'Master power partly off' : 'Master power off', 'warn']);
    if (isOn(find(/fault active/i, 'binary_sensor'))) c.push(['alert', 'Fault: see Settings', 'warn']);
    var up = updInfo();
    if (up.ready || up.busy) c.push(['star', up.busy ? 'Updating' : 'Update ready', 'on upd']);
    if (!c.length) return '';
    return '<div class="caps">' + c.map(function (x) {
      return /upd/.test(x[2]) ? '<button class="cap ' + x[2] + '" data-act="view" data-n="settings">' + ic(x[0], 16) + esc(x[1]) + '</button>'
        : '<span class="cap ' + x[2] + '">' + ic(x[0], 16) + esc(x[1]) + '</span>';
    }).join('') + '</div>';
  }
  // The battery monitor is working out the charge again (after a new battery or a capacity change).
  function calibrating() { return isOn(find(/^battery calibrating$/i, 'binary_sensor')); }
  // How long the battery lasts at current use, or until it is full, in the unit's own words: [title, detail].
  // Null on firmware that doesn't work it out, and when there is nothing to add, such as a full battery.
  // The apps word it the same way (testdata/battery-time.json in their repository).
  function batteryTime(cur) {
    var c = find(/^battery cutoff$/i, 'number'), cut = c ? typeof c.value === 'number' ? c.value : parseFloat(c.state) : NaN;
    var left = num(/^battery time left$/i), full = num(/^battery time to full$/i);
    var use = (!isFinite(cut) ? 'To cutoff' : cut > 0 ? 'To ' + cut + '%' : 'To empty') + ' at current use';
    function time(m) {   // the unit has rounded it: "55 min", "1 h 10 min", "9.5 h", "18 h"
      if (m === null || m <= 0) return '';
      if (m < 120) return m < 60 ? m + ' min' : '1 h' + (m > 60 ? ' ' + (m - 60) + ' min' : '');
      return (m < 600 ? Math.round(m / 30) / 2 : Math.round(m / 60)) + ' h';
    }
    switch (txt(/^battery time status$/i)) {
      case 'Time left': return time(left) ? [time(left) + ' left', use] : null;
      case 'Over 2 days left': return ['Over 2 days left', use];
      case 'Time to full': return time(full) ? [time(full), 'Until full'] : null;
      case 'Charging slowly': return ['Charging slowly', 'On solar alone'];
      case 'Holding steady': return ['Holding steady', 'Charging matches use'];
      case 'Working it out': return ['Working it out', cur > 0 ? 'Waiting for a steady charge' : 'Waiting for steady use'];
      case 'Timing a charge': return ['Timing this charge', 'Shows a time after one full charge'];
      case 'Nearly full': return ['Nearly full', 'Finishing charge'];
      case 'Over 2 days to full': return ['Over 2 days to full', 'At this rate'];
      case 'At or under cutoff': return [!isFinite(cut) ? 'Battery low' : cut > 0 ? 'At or under ' + cut + '%' : 'Battery empty', 'Needs charging'];
    }
    return null;
  }
  function battery() {
    var soc = num(/state of charge|battery so[ch]/i), cur = num(/^battery current$/i), load = num(/^load current$/i);
    var v = soc === null ? 0 : Math.max(0, Math.min(100, soc)), R = 52, L = 2 * Math.PI * R;
    var ring = '<svg class="ring" viewBox="0 0 120 120"><circle cx="60" cy="60" r="' + R + '" class="rt"/>' +
      '<circle cx="60" cy="60" r="' + R + '" class="rv' + (soc !== null && soc <= 25 ? ' low' : '') + '" stroke-dasharray="' + (L * v / 100).toFixed(1) + ' ' + L.toFixed(1) + '"/></svg>';
    var hist = hasHistory(), ls = loadSplit(), time = batteryTime(cur);
    var histBtn = '<button class="hl" data-act="view" data-n="history">' + ic('chart', 16) + 'History' + ic('next', 16) + '</button>';
    // History on the left and Loads on the right, under everything else, as in the apps.
    var foot = hist || ls ? '<div class="bfoot">' + (hist ? histBtn : '<i></i>') +
      (ls ? '<button class="hl" data-act="view" data-n="loads">' + ic('list', 16) + 'Loads' + ic('next', 16) + '</button>' : '') + '</div>' : '';
    return '<section class="glass bat' + (foot ? ' ls' : '') + (hist && !(ls && loadsOpen) ? ' tap" data-act="view" data-n="history' : '') + '">' +
      '<div class="rw">' + ring + '<div class="rl"><b>' + (soc === null ? '--' : Math.round(soc)) + '<small>%</small></b><span>' + (calibrating() ? 'Calibrating' : 'Battery') + '</span></div></div>' +
      '<div class="kv">' + (time ? '<div class="btime"><b>' + time[0] + '</b><span>' + time[1] + '</span></div>' : '') +
      kv(fmt(num(/^battery voltage$/i), 1, ' V'), 'Voltage') +
      kv(cur === null ? '--' : (cur > 0 ? '+' : '') + cur.toFixed(1) + ' A', txt(/^battery time status$/i) === 'Full' ? 'Full' : cur !== null && cur > 0 ? 'Charging' : 'Using') +
      (ls ? '<button class="kvb" data-act="loadsopen" aria-expanded="' + loadsOpen + '"><b>' + ls.total.toFixed(1) + ' A</b><span>Loads' +
        ic(loadsOpen ? 'up' : 'down', 14) + '</span></button>' : kv(fmt(load, 1, ' A'), 'Loads')) +
      kv(esc(txt(/charging stage/i) || '--'), 'Stage') + '</div>' +
      (ls && loadsOpen ? splitRow(ls) : '') + foot + '</section>';
  }
  // The load split, opened under the battery figures by tapping Loads: a bar, then each switch
  // that is on with what it draws, biggest first, and the mixed rest.
  function splitRow(ls) {
    var bar = '', rows = '', V = num(/^battery voltage$/i) || 13.2;
    ls.parts.concat([ls.mix]).forEach(function (p) {
      if (p.a > 0) bar += '<i style="flex:' + p.a.toFixed(2) + ';' + p.s + '"></i>';
      rows += '<div class="lrow' + (p === ls.mix ? ' mut' : '') + '"><i class="dot" style="' + p.s + '"></i><span>' + esc(p.n) + '</span>' +
        '<b>' + p.a.toFixed(1) + ' A</b><em>' + Math.round(p.a * V) + ' W</em></div>';
    });
    return '<div class="lsplit"><span class="lbar">' + bar + '</span>' + rows + '</div>';
  }
  // What the unit has learned each switch draws, from "Learned Loads": "module.output" -> {a, n, f},
  // f for a fridge.
  function learnedLoads() {
    var out = {};
    txt(/^learned loads$/i).split(';').forEach(function (p) {
      var m = /^(\d+\.\d+)=([\d.]+)\/(\d+)(f?)$/.exec(p.trim());
      if (m) out[m[1]] = { a: +m[2], n: +m[3], f: !!m[4] };
    });
    return out;
  }
  // The baseline load the unit has measured, from "base=amps;" in "Learned Loads": 0 until known.
  function learnedBase() {
    var m = /(?:^|;)\s*base=([\d.]+)\s*(?:;|$)/.exec(txt(/^learned loads$/i));
    return m ? +m[1] : 0;
  }
  function slotOf(cfg) { var m = /^module (\d) output (\d+)$/i.exec(cfg); return m ? m[1] + '.' + m[2] : ''; }
  // "48" -> "Rogue": the type of each IO module, from "Module Types".
  function moduleTypes() { return parsePairs(txt(/^module types$/i), ';'); }
  // The short tag Customise shows for a slot: "Rogue 2 out 6", "Prime tank 3". A type with one
  // module leaves out its number.
  function slotTag(cfg) {
    var m = /^module (\d+) (output|tank) (\d+)$/i.exec(cfg || '');
    if (!m) return '';
    var types = moduleTypes(), map = chanMap(), nodes = {}, k;
    for (k in map) { var mm = /^module (\d+) /i.exec(k); if (mm) nodes[mm[1]] = map[k].split('.')[0]; }
    var t = types[nodes[m[1]]] || 'Module', same = [];
    for (k in nodes) if ((types[nodes[k]] || 'Module') === t) same.push(+k);
    same.sort(function (a, b) { return a - b; });
    var n = same.length > 1 ? ' ' + (same.indexOf(+m[1]) + 1) : '';
    return t + n + ' ' + (/output/i.test(m[2]) ? 'out ' : 'tank ') + m[3];
  }
  function slotType(cfg) {
    var m = /^module (\d+) /i.exec(cfg || ''), map = chanMap();
    if (!m) return '';
    for (var k in map) if (k.indexOf('Module ' + m[1] + ' ') === 0) return moduleTypes()[map[k].split('.')[0]] || '';
    return '';
  }
  // The load split now, as the unit works it out ("Load Split"). Until that arrives it is worked out
  // here in a simpler way: the switches that are on share the load above the baseline. Those that draw the same whenever they're on take what they draw first, scaled down
  // together if they add up to more, and a fridge takes what is left, up to the most it draws. The
  // mixed rest is never less than the baseline unless the whole load is. Biggest first. Null until a
  // switch's draw is learned, or with the split hidden in Settings.
  function loadSplit(always) {
    var load = num(/^load current$/i), L = learnedLoads(), show = find(/^show load split$/i, 'switch');
    if (load === null || !Object.keys(L).length || (!always && show && !isOn(show))) return null;
    var S = splitNow(), ours = S.total !== undefined && S.mixed !== undefined, parts = [], fixed = 0, cyc = 0;
    allSwitches().forEach(function (x) {
      var k = slotOf(x.cfg), l = L[k];
      if (ours) { if (k && S[k] !== undefined) parts.push({ n: x.name, i: x.icon, a: +S[k] || 0, k: k, f: !!(l && l.f) }); return; }
      if (!l || !isOn(ents['switch/' + x.cfg])) return;
      parts.push({ n: x.name, i: x.icon, a: l.a, k: k, f: l.f });
      if (l.f) cyc += l.a; else fixed += l.a;
    });
    var above = Math.max(0, load - learnedBase());
    var kf = fixed > above && fixed > 0 ? above / fixed : 1;
    var kc = cyc > 0 ? Math.min(1, Math.max(0, above - fixed * kf) / cyc) : 0;
    if (!ours) parts.forEach(function (p) { p.a *= p.f ? kc : kf; });
    parts.sort(function (a, b) { return b.a - a.a; });
    // Clearly different colours, the theme's accent first, leaving out the one that looks like it. No
    // violet or teal: those mean mains and car.
    var near = { spring: '#4f9a3a', summer: '#e0861e', autumn: '#e0861e', winter: '#3d7fc0' }[document.documentElement.getAttribute('data-theme')];
    var COL = ['var(--acc)'].concat(['#3d7fc0', '#c2508f', '#4f9a3a', '#cf4b5b', '#8a6242', '#e0861e'].filter(function (c) { return c !== near; }));
    parts.forEach(function (p, i) { p.s = 'background:' + COL[i % COL.length]; p.c = COL[i % COL.length]; });
    return { total: ours ? +S.total : load, parts: parts, mix: { n: 'Mixed', a: ours ? +S.mixed : Math.max(0, load - fixed * kf - cyc * kc), s: 'background:var(--mut);opacity:.35', c: 'var(--mut)' }, learned: L };
  }
  function kv(v, l) { return '<div><b>' + v + '</b><span>' + l + '</span></div>'; }

  function sources() {
    var s = [
      { n: 'Mains', c: 'mains', i: 'plug', on: isOn(find(/mains connected|ac input active/i, 'binary_sensor')), v: num(/mains input current|ac input current/i), u: ' A' },
      { n: 'Vehicle', c: 'car', i: 'car', on: isOn(find(/car charging|dc input active/i, 'binary_sensor')), v: num(/car input current|dc input current/i), u: ' A' },
      { n: 'Solar', c: 'solar', i: 'sun', on: isOn(find(/solar charging|solar input active/i, 'binary_sensor')), v: num(/^solar power$/i), u: ' W' }
    ];
    var h = '<h2>Charging</h2><div class="glass srcs" role="list">';
    s.forEach(function (x) {
      var val = !linkOk() ? '--' : x.on ? (x.v === null ? 'Active' : fmt(x.v, x.u === ' W' ? 0 : 1, x.u)) : 'Not charging';
      h += '<div class="srci src-' + x.c + (x.on && linkOk() ? ' on' : '') + '" role="listitem">' +
        '<span class="si">' + ic(x.i, 18) + x.n + '</span><b>' + val + '</b>' +
        (x.on && linkOk() ? '<span class="flow"><i></i></span>' : '') + '</div>';
    });
    return h + '</div>';
  }

  function tankList() {
    var map = chanMap(), lab = labels(), lay = layout(), list = [];
    for (var k in ents) {
      var e = ents[k];
      if (e.domain !== 'sensor' || !/tank|water/i.test(e.name) || typeof e.value !== 'number' || e.uom !== '%') continue;
      var lk = look(e.name, map, lab, lay), v = Math.max(0, Math.min(100, e.value)), grey = /grey|gray|black/i.test(lk.name + ' ' + e.name);
      if (!lk.shown) continue;
      list.push({ name: lk.name.replace(/ tank$/i, ''), v: v, grey: grey, warn: grey ? v >= 75 : v <= 25, cfg: e.name, key: lk.key, p: (lay[lk.key] || {}).p });
    }
    return list.sort(tankCmp);
  }
  // Names the owner, RedVision or the config gave switches and tanks, and the page title: the page
  // shows them as they are, even when one is also a word the page translates.
  function names() {
    var o = {}, t = find(/^page title$/i, 'text');
    if (t && t.state) o[t.state] = 1;
    order.forEach(function (n) { o[n] = 1; o[swName(n)] = 1; });
    for (var k in ents) if (ents[k].domain === 'switch' || ents[k].domain === 'light') o[ents[k].name] = 1;
    tankList().forEach(function (x) { o[x.name] = 1; o[x.cfg] = 1; });
    ((auth && auth.kiosks) || []).forEach(function (k) { o[k.name] = 1; });
    ((ld && ld.items) || []).forEach(function (i) { o[i.name] = 1; });
    ((ld && ld.test && ld.test.results) || []).forEach(function (x) { if (x.name) o[x.name] = 1; });
    (tpls || []).concat(BUILTIN).forEach(function (t) { if (t && t.name) o[t.name] = 1; });
    var c = curTpl().name; if (c) o[c] = 1;
    return o;
  }
  // Tanks in the order the owner chose in Customise, otherwise by name (Water Tank 1, 2, 3) with grey water last.
  function tankCmp(a, b) {
    if (a.p !== undefined || b.p !== undefined) return a.p === undefined ? 1 : b.p === undefined ? -1 : a.p - b.p;
    return (a.grey ? 1 : 0) - (b.grey ? 1 : 0) || a.name.localeCompare(b.name, undefined, { numeric: true }) || a.cfg.localeCompare(b.cfg, undefined, { numeric: true });
  }
  function tanks() {
    var list = tankList();
    if (!list.length) return '';
    var h = '<h2>Water</h2><div class="tanks">';
    list.forEach(function (t) {
      h += '<div class="glass tk' + (t.grey ? ' grey' : '') + (t.warn ? ' warn' : '') + '"><div class="lvl"><i style="height:' + t.v + '%"></i></div>' +
        '<b>' + Math.round(t.v) + '%</b><span>' + esc(t.name) + '</span></div>';
    });
    return h + '</div>';
  }

  // The Webasto aircon in Zone RV vans, sent by the AtomS3R's infrared LED. A tile on the home
  // page opens a sheet with the controls. The aircon can't reply, so both show what was last sent.
  // Changing it needs the same sign-in as the lights.
  var AC_MODES = [['COOL', 'Cool'], ['HEAT', 'Heat'], ['HEAT_COOL', 'Auto'], ['DRY', 'Dry'], ['FAN_ONLY', 'Fan']];
  var AC_FANS = [['AUTO', 'Auto'], ['LOW', 'Low'], ['MEDIUM', 'Med'], ['HIGH', 'High']];
  var acOpen = false, acLast = 'HEAT_COOL';   // the mode Turn on uses: the last one seen running
  try { if (/^(COOL|HEAT|HEAT_COOL|DRY|FAN_ONLY)$/.test(localStorage.cvAcLast)) acLast = localStorage.cvAcLast; } catch (e) {}
  function acState() {
    var ac = find(/^air conditioner$/i, 'climate');
    // Hidden until turned on in Settings, and only with a Zone RV template: the unit's rules too.
    if (!ac || !isOn(find(/^air conditioner control$/i, 'switch')) || curTpl().name.indexOf('Zone RV') !== 0) return null;
    var m = ac.mode || 'OFF';
    // It needs 240 V: mains power or the inverter on (Zone RV output 50.21), read over a live link.
    var ready = linkOk() && (isOn(find(/^mains connected$/i, 'binary_sensor')) || isOn(find(/^module 3 output 10$/i, 'switch')));
    return { ac: ac, m: m, on: m !== 'OFF', t: isFinite(ac.target) ? ac.target : 24, ready: ready, go: level() >= 2 && ready };   // the same sign-in as the lights
  }
  function acLabel(o) {
    var name = (AC_MODES.filter(function (x) { return x[0] === o.m; })[0] || [0, ''])[1];
    return o.on ? name + (o.m === 'FAN_ONLY' ? '' : ' ' + o.t + ' °C') : 'Off';
  }
  function aircon() {
    var o = acState();
    if (!o) return '';
    return '<h2>Air conditioner</h2><button class="glass tile actile' + (o.on ? ' on' : '') + '" data-act="acopen">' +
      '<span class="bub">' + ic('aircon', 22) + '</span><span class="nm">Aircon<small>' + esc(acLabel(o)) + '</small></span>' + ic('next', 20) + '</button>';
  }
  function acSheet() {
    if (!acOpen || ask || dimFor) return '';
    var o = acState();
    if (!o) { acOpen = false; return ''; }
    var dis = o.go ? '' : ' disabled';
    function seg(key, list, cur) {
      return '<div class="seg">' + list.map(function (x) {
        return '<button class="' + (cur === x[0] ? 'sel' : '') + '" data-act="acset" data-n="' + key + '=' + x[0] + '"' + dis + '>' + x[1] + '</button>';
      }).join('') + '</div>';
    }
    var h = '<div class="scrim" data-act="acclose"></div><div class="glass sheet acs"><p>Air conditioner' +
      // Every frame carries the whole state: resending it brings the aircon back to what the page
      // shows after the handheld remote or the ceiling button changed it.
      '<button class="acre" data-act="acset" data-n="mode=' + o.m + '" aria-label="Send again"' + dis + '>' + ic('refresh', 20) + '</button></p>' + seg('mode', AC_MODES, o.on ? o.m : '');
    if (o.m !== 'FAN_ONLY') h += '<div class="row act"><button class="b" data-act="acset" data-n="target_temperature=' + (o.t - 1) + '"' + (o.go && o.t > 16 ? '' : ' disabled') +
      ' aria-label="Colder">-</button><b>' + o.t + ' °C</b><button class="b" data-act="acset" data-n="target_temperature=' + (o.t + 1) + '"' +
      (o.go && o.t < 30 ? '' : ' disabled') + ' aria-label="Warmer">+</button></div>';
    // As the handheld remote: dry runs on low fan, and Auto fan is only in cool and heat.
    if (o.m !== 'DRY') h += '<p class="lab">Fan</p>' + seg('fan_mode', AC_FANS.filter(function (x) { return x[0] !== 'AUTO' || /^(OFF|COOL|HEAT)$/.test(o.m); }), o.ac.fan);
    if (o.m === 'COOL' || o.m === 'HEAT') h += '<p class="lab">Sleep</p>' + seg('preset', [['SLEEP', 'On'], ['NONE', 'Off']], o.ac.preset === 'SLEEP' ? 'SLEEP' : 'NONE');
    // Turn off always works while it runs: an Off frame needs neither 240 V nor the display link.
    var pw = o.on && level() >= 2 ? '' : dis;
    return h + '<div class="row"><button class="b' + (o.on ? ' warn' : ' acc') + '" data-act="acset" data-n="mode=' + (o.on ? 'OFF' : acLast) + '"' + pw + '>' +
      ic('power', 18) + (o.on ? 'Turn off' : 'Turn on') + '</button><button class="b" data-act="acclose">Done</button></div></div>';
  }


  // Brightness of a dimmable light, 1-100, or null when the unit has none for it.
  function bright(cfg) {
    var e = ents['number/' + cfg + ' Brightness'], v = e ? parseFloat(e.value) : NaN;   // the unit sends the value as text
    return isFinite(v) ? Math.round(v) : e ? 100 : null;
  }
  function switches(sw) {
    var groups = { 'Lights': [], 'Water': [], 'Power and devices': [] };
    sw.forEach(function (x) { if (x.shown) groups[group(x.name)].push(x); });
    groups.Lights.sort(function (a, b) { return (/^all /i.test(b.cfg) ? 1 : 0) - (/^all /i.test(a.cfg) ? 1 : 0); });
    var h = '', mt = masterTile();
    ['Lights', 'Water', 'Power and devices'].forEach(function (g) {
      var list = groups[g], last = g === 'Power and devices' ? mt : '';
      if (!list.length && !last) return;
      var count = list.filter(function (x) { return !/^all /i.test(x.cfg) && shownOn(x.cfg); }).length;
      h += '<h2>' + g + (count ? '<span>' + count + ' on</span>' : '') + '</h2><div class="grid">';
      list.forEach(function (x) {
        var pr = pressing[x.cfg], on = shownOn(x.cfg), all = /^all /i.test(x.cfg), asks = CONFIRM_OFF.test(x.name), lkd = !pr && !on && isLocked(x.cfg);
        var lv = x.dim ? bright(x.cfg) : null;
        // A dimmable light: the icon switches it, the rest of the tile opens its dimmer.
        h += '<button class="glass tile sw' + (on ? ' on' : '') + (pr ? ' busy' : '') + (all ? ' all' : '') + (lv !== null ? ' dim' : '') + (lkd ? ' lkd' : '') + '" data-act="' + (lv !== null ? 'dimopen' : 'sw') + '" data-n="' + esc(x.cfg) + '"' +
'>' +
          (lv !== null ? '<span class="bub" role="button" aria-label="Turn ' + (on ? 'off' : 'on') + '" data-act="sw" data-n="' + esc(x.cfg) + '">' : '<span class="bub">') +
          ic(x.icon, 22) + '</span><span class="nm">' + esc(x.name) + '</span>' +
          '<small>' + (lkd ? ic('lock', 14) + '<span>Locked by Master Switch</span>' : pr ? (on ? 'Turning on' : 'Turning off') : on ? 'On' + (lv !== null ? ', ' + lv + '%' : '') : 'Off') + (asks && !lkd ? ' <span class="asks" title="Asks before turning off">' + ic('guard', 11) + '</span>' : '') + '</small></button>';
      });
      h += last + '</div>';
    });
    var dx = dimFor && sw.filter(function (y) { return y.cfg === dimFor; })[0], dl = dx ? bright(dx.cfg) : null;
    if (dx && dl !== null && !ask) {
      var don = shownOn(dx.cfg);
      h += '<div class="scrim" data-act="dimclose"></div><div class="glass sheet dimmer"><p>' + esc(dx.name) + '</p>' +
        '<div class="vsl' + (don ? ' on' : '') + '" data-n="' + esc(dx.cfg) + '" style="--lv:' + dl + '%" role="slider" aria-label="Brightness" aria-valuemin="1" aria-valuemax="100" aria-valuenow="' + dl + '">' +
        '<b>' + (don ? dl + '%' : 'Off') + '</b></div>' +
        '<div class="row pre">' + [25, 50, 75, 100].map(function (v) {
          return '<button class="b' + (don && dl === v ? ' acc' : '') + '" data-act="dimset" data-n="' + v + '">' + v + '%</button>';
        }).join('') + '</div>' +
        '<div class="row"><button class="b" data-act="sw" data-n="' + esc(dx.cfg) + '">' + (don ? 'Turn off' : 'Turn on') + '</button>' +
        '<button class="b acc" data-act="dimclose">Done</button></div></div>';
    }
    if (ask) {
      var a = sw.filter(function (x) { return x.cfg === ask; })[0];
      h += '<div class="scrim" data-act="cancel"></div><div class="glass sheet"><p>' + (ask === MASTER ? 'Turn off master power?' : 'Turn off the ' + esc((a ? a.name : ask).toLowerCase()) + '?') + '</p><div class="row">' +
        '<button class="b" data-act="cancel">Cancel</button><button class="b warn" data-act="confirm">Turn off</button></div></div>';
    }
    return h;
  }

  function home() {
    var sw = allSwitches();
    // Two groups, stacked on a phone and side by side on a tablet or computer.
    var h = header() + '<main class="home">' + capsules(sw) + '<div class="hcol l"><h2>Status</h2>' + homeNotes() + battery();
    if (live && !linkOk()) {
      var mode = find(/connection$/i, 'select');
      if (isOn(find(/^display busy$/i, 'binary_sensor')))
        h += '<div class="note">The phone app is using the display.</div>';
      else h += '<div class="note">' + (mode && /off/i.test(mode.state) ? 'Connection is set to Off.' : 'Connecting to the display...') +
        ' <button class="lnk" data-act="checknow">Connect now</button></div>';
    }
    return h + sources() + tanks() + aircon() + levelTile() + '</div><div class="hcol r">' + switches(sw) + '</div></main>' + acSheet();
  }

  /* -------------------------------------------------------------- sign-in */
  // 0 sign-in page only, 1 view, 2 also switch outputs and pick colours, 3 admin (everything).
  function level() { return auth ? auth.level : 2; }
  function isAdmin() { return level() >= 3; }
  var pageFw = '', newFw = false;   // the firmware this page came from, and whether the unit has moved on
  // Not while someone is in the middle of something a reload would lose.
  function reloadIfIdle() {
    var ae = document.activeElement, typed = function (o) { return Object.keys(o).some(function (k) { return o[k]; }); };
    if (!newFw || codes || pairLink || ask || masterWait || masterWarn || view === 'setup' || custDirty() || Object.keys(adv).length || typed(edit) || testing() ||
      ae && /^(INPUT|SELECT|TEXTAREA)$/.test(ae.tagName)) return;
    newFw = false;
    location.reload();
  }
  function loadAuth() {
    return fetch('/auth/state', { cache: 'no-store' }).then(function (r) { return r.json(); })
      .then(function (j) {
        // The unit has new firmware since this page was opened: load the page that goes with it.
        if (pageFw && j.firmware && j.firmware !== pageFw) { newFw = true; reloadIfIdle(); }
        pageFw = pageFw || j.firmware;
        auth = j; schedule(); if (j.admin) { loadCrash(); loadAutoUpd(); }
      }).catch(function () {});
  }
  // The crash report in Settings: read it, or turn it on or off, or clear it (act).
  function loadCrash(act, done) {
    return authPost('/auth/crash', act ? 'do=' + act : 'x=1').then(function (j) { crash = j; schedule(); if (done) say(done); },
      function (e) { if (act) say(e.message); else crash = false; });
  }
  function authPost(path, body) {
    return fetch(path, { method: 'POST', headers: { 'Content-Type': 'application/x-www-form-urlencoded' }, body: body || 'x=1', credentials: 'same-origin' })
      .then(function (r) { return r.json().then(function (j) { if (!r.ok) { var er = new Error(j.error || 'Could not save.'); er.status = r.status; throw er; } return j; }); });
  }
  function pwFields(needCurrent) {
    function f(id, ph, ac) { return '<input id="' + id + '" type="password" autocomplete="' + ac + '" placeholder="' + ph + '" value="' + esc(edit[id] || '') + '">'; }
    return (needCurrent ? f('pwc', 'Current admin password', 'current-password') : '') +
      f('pwn', 'New password (6 or more characters)', 'new-password') + f('pwn2', 'New password again', 'new-password');
  }
  function savePw() {
    var n = edit.pwn || '';
    if (n.length < 6) { say('Use at least 6 characters.'); return; }
    if (n !== (edit.pwn2 || '')) { say('The two new passwords are different.'); return; }
    var first = !auth || !auth.set || !auth.codes;
    authPost('/auth/password', 'current=' + encodeURIComponent(edit.pwc || '') + '&new=' + encodeURIComponent(n))
      .then(function () { edit.pwc = edit.pwn = edit.pwn2 = undefined; accOpen = null; say('Admin password saved.'); signInChanged();
        return first ? makeCodes(n) : loadAuth(); })
      .catch(function (e) { say(e.message); });
  }
  function makeCodes(pw) {
    return authPost('/auth/codes', 'current=' + encodeURIComponent(pw || '')).then(function (j) { codes = j.codes; return loadAuth(); }, function (e) { say(e.message); });
  }
  function codesBox() {
    if (!codes) return '';
    return '<div class="codes"><p><b>Your backup codes</b></p><p class="mut">Each code signs you in once if you forget the password. Save them somewhere safe. ' +
      'They are only shown once.</p>' +
      '<ol translate="no">' + codes.map(function (c) { return '<li>' + esc(c) + '</li>'; }).join('') + '</ol>' +
      '<div class="row"><button class="b" data-act="codecopy">Copy</button><button class="b acc" data-act="codedone">I have saved them</button></div></div>';
  }
  // Settings: the Who can use this page and Admin cards. Each row says where it stands and offers one action; its form
  // opens in place only when asked for (accOpen).
  var accOpen = null;
  function accRow(label, value, act, btn) {
    return '<div class="acr"><div><b>' + label + '</b>' + (value ? '<span>' + value + '</span>' : '') + '</div>' +
      (btn ? '<button class="b sm" data-act="accopen" data-n="' + act + '">' + (accOpen === act ? 'Cancel' : btn) + '</button>' : '') + '</div>';
  }
  function pwPair(a, b, ph) {
    return '<input id="' + a + '" type="password" autocomplete="new-password" placeholder="' + ph + '" value="' + esc(edit[a] || '') + '">' +
      '<input id="' + b + '" type="password" autocomplete="new-password" placeholder="Again" value="' + esc(edit[b] || '') + '">';
  }
  function accessCard() {
    if (!auth) return '';
    if (codes) return '<section class="glass card"><h3>' + ic('lock', 20) + 'Backup codes</h3>' + codesBox() + '</section>';
    if (!auth.set || auth.recovered)
      return '<section class="glass card"><h3>' + ic('lock', 20) + 'Admin password</h3><p class="' + (auth.recovered ? 'warnt' : 'mut') + '">' +
        (auth.recovered ? 'You signed in with a backup code. Set a new admin password now.' : 'Settings need an admin password. Set one now.') + '</p>' +
        pwFields(false) + '<button class="b wide acc" data-act="pwsave">Save admin password</button></section>';

    // Who can use the page
    var h = '<section class="glass card"><h3>' + ic('lock', 20) + 'Who can use this page</h3>';
    if (auth.access) h += '<p class="mut">Everyone signs in once with the access password. Kiosks and admins don\'t need it.</p>';
    else h += '<div class="seg">' + [['control', 'Anyone'], ['view', 'View only'], ['off', 'Nobody']].map(function (o) {
        return '<button class="' + (auth.guest === o[0] ? 'sel' : '') + '" data-act="guest" data-n="' + o[0] + '">' + o[1] + '</button>';
      }).join('') + '</div><p class="mut">' + ({ control: worded('Anyone on the {van}\'s Wi-Fi can switch things.', 'Anyone on the same Wi-Fi as the unit can switch things.'),
        view: worded('Anyone on the {van}\'s Wi-Fi can look, but not switch.', 'Anyone on the same Wi-Fi as the unit can look, but not switch.'),
        off: 'Only kiosks and admins.' })[auth.guest] + '</p>';
    h += accRow('Access password', auth.access ? 'On' : 'Off', 'acc', auth.access ? 'Change' : 'Set');
    if (accOpen === 'acc')
      h += '<div class="af">' + pwPair('ac1', 'ac2', 'New access password') +
        '<div class="row"><button class="b acc" data-act="accsave">Save</button>' + (auth.access ? '<button class="b" data-act="accclear">Turn off</button>' : '') + '</div>' +
        '<p class="mut">For family and friends: they can switch things, not change settings.</p></div>';
    var ks = auth.kiosks || [];
    h += accRow('Kiosks', ks.length ? ks.length + ' tablet' + (ks.length > 1 ? 's' : '') : 'None', 'kiosk', 'Add this device');
    ks.forEach(function (k) {
      h += '<div class="acr sub"><span>' + esc(k.name) + (k['this'] ? ' (this device)' : '') + '</span><button class="lnk" data-act="kioskdel" data-n="' + k.id + '">Remove</button></div>';
    });
    if (accOpen === 'kiosk')
      h += '<div class="af"><input id="kname" maxlength="23" placeholder="Name, like Lounge tablet" value="' + esc(edit.kname || '') + '">' +
        '<button class="b wide acc" data-act="kioskadd">Make this device a kiosk</button>' +
        '<p class="mut">It stays signed in, and can\'t change settings. ' + tip('To keep it on this page, use Guided Access (iPad) or screen pinning (Android).') + '</p></div>';
    h += '</section>';

    // Admin
    h += '<section class="glass card"><h3>' + ic('shield', 20) + 'Admin</h3>';
    h += accRow('Admin password', 'Sign-in lasts 15 minutes', 'pw', 'Change');
    if (accOpen === 'pw')
      h += '<div class="af">' + pwFields(true) + '<button class="b wide acc" data-act="pwsave">Save</button></div>';
    h += accRow('Backup codes', auth.codes + ' of 8 left', 'codes', 'New codes');
    if (accOpen === 'codes')
      h += '<div class="af"><input id="pwcd" type="password" autocomplete="current-password" placeholder="Admin password" value="' + esc(edit.pwcd || '') + '">' +
        '<button class="b wide acc" data-act="codesnew">Make new codes</button><p class="mut">The old codes stop working.</p></div>';
    h += '<div class="row"><button class="b" data-act="signout">Sign out</button><button class="b" data-act="signoutall">Sign out others</button></div>';
    return h + '</section>';
  }

  /* --------------------------------------------------------- setup wizard */
  // Opens by itself while no display is paired or no page password is set (unless skipped on this
  // device), and again from Settings.
  var laterNow = false;
  var namesAt = 0;        // when Read names was last tapped: no "no names" warning while it reads
  var STEPS = ['Welcome', 'Find your display', 'Pair', 'Your switches', 'Connection', 'Admin password', 'All done'];
  function needsSetup() {
    var mac = find(/display mac/i, 'text');
    if (laterNow) return false;   // "Finish later": not again until the page is reloaded
    try { if (localStorage.cvSetupSkipped) return false; } catch (e) {}
    return !!mac && auth !== null && (!mac.state || !auth.set);
  }
  function wizard() {
    var h = '<header><div class="hd"><h1>Set up</h1><span class="chip">Step ' + (step + 1) + ' of ' + STEPS.length + ': ' + STEPS[step] + '</span></div>' +
      (step ? '<button class="b sm" data-act="wizlater">Finish later</button>' : '<button class="b sm" data-act="wizskip">Skip</button>') + '</header><main>' +
      '<div class="dots">' + STEPS.map(function (x, i) { return '<i class="' + (i < step ? 'done' : i === step ? 'cur' : '') + '"></i>'; }).join('') + '</div>' +
      '<section class="glass card wiz">';
    var mac = find(/display mac/i, 'text'), found = txt(/display found/i), m = (found.match(/([0-9A-F]{2}:){5}[0-9A-F]{2}/i) || [])[0];
    var link = txt(/link status/i), ok = linkOk(), nraw = txt(/^switch names$/i);
    // A read that got nothing back leaves "none received": that's no names, so the step asks again.
    var names = /=/.test(nraw) ? nraw : '', nfail = !!nraw && !names;
    if (step === 0) {
      var t = find(/^page title$/i, 'text');
      h += '<div class="hero">' + ic('fire', 40) + '</div><h3>Welcome</h3>' +
        '<p>This unit talks to your RedVision display over Bluetooth. Check the battery and water and switch things from your phone.</p>' +
        '<p>Setup takes about five minutes. Sit where you can see the RedVision display.</p>' +
        (t ? '<label>What should we call it?<input id="ttl" maxlength="32" placeholder="' + esc(defTitle()) + '" value="' + esc(edit.ttl !== undefined ? edit.ttl : (t.state || defTitle())) + '"></label>' : '') + fittedSel() +
        (find(/^page theme$/i, 'select') ? '<p class="lab">Pick your colours</p><div class="sw4">' + Object.keys(THEMES).map(function (k) {
          var th = find(/^page theme$/i, 'select');
          return '<button class="swatch s-' + k + (String(th.state).toLowerCase() === k ? ' sel' : '') + '" data-act="theme" data-n="' + THEMES[k] + '"><i></i>' + THEMES[k] + '</button>';
        }).join('') + '</div>' : '');
    } else if (step === 1) {
      h += '<div class="hero">' + ic('bt', 40) + '</div><h3>Find your display</h3>' +
        '<ol><li>On the display, open <b>Settings</b>, <b>Bluetooth</b>.</li>' +
        '<li>Close the RedVision app on every phone and tablet nearby. The display talks to one device at a time.</li></ol>' +
        (mac && mac.state ? '<p class="okt">' + ic('check', 18) + ' Display saved: ' + esc(mac.state) + '</p>' :
          m ? '<p class="okt">' + ic('check', 18) + ' Found: ' + esc(found) + '</p><button class="b wide acc" data-act="usefound">Use this display</button>' :
            '<p class="mut wait">Looking for the display...</p><p class="mut">If nothing shows after a minute, check the display is on Settings, Bluetooth and the RedVision app is closed.</p>');
    } else if (step === 2) {
      h += '<div class="hero">' + ic('lock', 40) + '</div><h3>Pair with the display</h3>' +
        (ok ? '<p class="okt">' + ic('check', 18) + ' Paired and connected.</p>' :
          '<ol><li>Keep the display on <b>Settings</b>, <b>Bluetooth</b>.</li>' +
          '<li>Tap <b>Pair now</b> below.</li><li>A 6-digit code appears on the display. Type it here. It sends on the sixth digit.</li></ol>' +
          (isOn(find(/pairing required/i, 'binary_sensor')) ? '<p class="warnt">The display is waiting for the code.</p>' : '') +
          '<div class="row"><button class="b acc" data-act="pair">Pair now</button>' +
          '<input id="code" inputmode="numeric" maxlength="6" placeholder="123456" value="' + esc(codeVal) + '"></div>' +
          '<p class="mut">Status: ' + esc(link || 'waiting') + '</p>');
    } else if (step === 3) {
      var cnt = names ? names.split('; ').filter(function (x) { return !GENERIC.test(x.split('=')[1] || '') && !/input|ignition|master|voltage|current|solenoid/i.test(x); }).length : 0;
      h += '<div class="hero">' + ic('list', 40) + '</div><h3>Your switches</h3>' +
        '<p>The unit reads your switch names from the display.</p>' +
        (names ? '<p class="okt">' + ic('check', 18) + ' Read ' + cnt + ' names.</p>' + tplWizard() + '<p class="mut">' + worded('You can change these later in Settings, Your {van}.', 'You can change these later in Settings, Your setup.') + '</p>' :
          ok ? (nfail && Date.now() - namesAt > 45000 ? '<p class="warnt">No names came back. Try again.</p>' : '') + '<button class="b wide acc" data-act="readnames">Read names now</button><p class="mut">Takes about half a minute.</p>' :
            '<p class="mut">Waiting for the connection to the display...</p>');
    } else if (step === 4) {
      var mode = find(/connection$/i, 'select');
      h += '<div class="hero">' + ic('bt', 40) + '</div><h3>How should it connect?</h3>' +
        '<p>The display talks to one thing at a time: this unit or the RedVision app.</p>';
      if (mode) [['Connect when in use', 'Best if you still use the RedVision app sometimes. Connects while the page or app is open, and checks every few minutes for Home Assistant.'],
        ['Always on', 'For a kiosk tablet, or Home Assistant and dashboard data 24/7. The RedVision app can\'t connect.'],
        ['Off (phone app)', 'Leaves the display to the phone app.']].forEach(function (o) {
          h += '<button class="opt' + (mode.state === o[0] ? ' sel' : '') + '" data-act="wizmode" data-n="' + o[0] + '"><b>' + o[0] + '</b><span>' + o[1] + '</span></button>';
        });
    } else if (step === 5) {
      h += '<div class="hero">' + ic('lock', 40) + '</div><h3>Admin password</h3>';
      if (codes) h += codesBox();
      else if (auth && auth.set) h += '<p class="okt">' + ic('check', 18) + ' Admin password set.</p><p class="mut">You can add family access and kiosk tablets later in Settings.</p>';
      else h += '<p>' + worded('This password protects the settings. Anyone on the {van}\'s Wi-Fi can still use the switches until you change that.', 'This password protects the settings. Anyone on the same Wi-Fi as the unit can still use the switches until you change that.') + '</p>' +
        pwFields(false) + '<button class="b wide acc" data-act="pwsave">Save admin password</button>' +
        '<p class="mut">Next you get backup codes in case you forget it.</p>';
    } else {
      h += '<div class="hero">' + ic('star', 40) + '</div><h3>All done</h3>' +
        '<p>Bookmark this page, or add it to your home screen (Share, Add to Home Screen).</p>' +
        '<p><b>' + esc(worded('Away from the {van}:', 'Away from {name}:')) + '</b> see the remote access guide.</p>' +
        '<p class="mut">Everything here can be changed later under the gear icon.</p>';
    }
    var canNext = step === 1 ? !!(mac && mac.state) : step === 2 ? ok : step === 3 ? !!names : step === 5 ? !!(auth && auth.set && !codes) : true;
    h += '</section><div class="row nav">' + (step ? '<button class="b" data-act="wizback">Back</button>' : '') +
      (step < STEPS.length - 1 ? '<button class="b acc" data-act="wiznext"' + (canNext ? '' : ' disabled') + '>Next</button>' +
        (!canNext && step > 0 ? '' : '') : '<button class="b acc" data-act="wizdone">Finish</button>') + '</div>' +
      (!canNext && step === 3 ? '<p class="foot"><button class="lnk" data-act="wiznext2">Skip this step</button></p>' : '');
    return h + '</main>';
  }

  /* ----------------------------------------------------------------- help */
  // History the RedVision display keeps: each log is "newest,...,oldest".
  // An entry that is blank, broken or out of range (250 = calibrating) stays in its place as NaN, a
  // gap, so the entries after it keep their hour or day. Gaps at the old end are dropped.
  function hlog(rx, top) {
    var t = txt(rx).trim(), a = t === '' ? [] : t.split(',').map(function (x) {
      var v = x.trim() === '' ? NaN : +x;
      return isFinite(v) && v >= 0 && (top === undefined || v <= top) ? v : NaN;
    });
    while (a.length && isNaN(a[a.length - 1])) a.pop();
    return a;
  }
  function hpct(rx) { return hlog(rx, 100); }
  function real(a) { return a.filter(isFinite); }
  function hasHistory() {
    return [hpct(/^battery hourly log$/i), hpct(/^battery daily lowest log$/i), hpct(/^battery daily highest log$/i),
      hlog(/^solar daily log$/i), hlog(/^solar hourly log$/i)].some(function (a) { return a.length > 0; });
  }
  var hsel = {};          // history chart -> index the owner tapped
  function wh(v) { return v >= 1000 ? (v / 1000).toFixed(v >= 10000 ? 0 : 1) + ' kWh' : Math.round(v) + ' Wh'; }
  function niceMax(m) {
    if (!(m > 0)) return 1;
    var p = Math.pow(10, Math.floor(Math.log(m) / Math.LN10)), k = [1, 2, 2.5, 5, 10];
    for (var i = 0; i < k.length; i++) if (k[i] * p >= m) return k[i] * p;
    return 10 * p;
  }
  // One chart, oldest on the left. kind: line, bars or range (lo..hi). Tapping a column shows its value.
  function hchart(id, kind, vals, max, lab, fmtv, hi) {
    var n = vals.length, bw = 300 / n, sel = hsel[id] < n ? hsel[id] : undefined, y = function (v) { return (100 - Math.max(0, Math.min(v, max)) / max * 96).toFixed(1); };
    var s = '', i, x;
    [0.25, 0.5, 0.75, 1].forEach(function (f) { s += '<line class="gl" x1="0" x2="300" y1="' + y(max * f) + '" y2="' + y(max * f) + '" vector-effect="non-scaling-stroke"/>'; });
    if (kind === 'line') {
      // A gap breaks the line: each run of readings is its own piece.
      var runs = [], run = null, ar = '', ln = '';
      vals.forEach(function (v, j) {
        if (!isFinite(v)) { run = null; return; }
        if (!run) runs.push(run = []);
        run.push({ x: ((j + 0.5) * bw).toFixed(1), p: ((j + 0.5) * bw).toFixed(1) + ',' + y(v) });
      });
      runs.forEach(function (r) {
        var pts = r.map(function (q) { return q.p; });
        if (pts.length === 1) pts.push(pts[0]);   // one reading alone: a dot
        ar += 'M' + r[0].x + ',100L' + pts.join('L') + 'L' + r[r.length - 1].x + ',100Z';
        ln += 'M' + pts.join('L');
      });
      if (ln) s += '<path class="ar" d="' + ar + '"/><path class="ln" d="' + ln + '" vector-effect="non-scaling-stroke"/>';
      if (sel !== undefined) { x = ((sel + 0.5) * bw).toFixed(1); s += '<line class="cur" x1="' + x + '" x2="' + x + '" y1="0" y2="100" vector-effect="non-scaling-stroke"/>'; }
    } else {
      for (i = 0; i < n; i++) {
        var v = vals[i], top = kind === 'range' ? hi[i] : v, bot = kind === 'range' ? v : 0;
        if (kind === 'range') { if (!isFinite(top)) top = v; if (!isFinite(bot)) bot = v = top; }
        if (!isFinite(top) || !isFinite(bot)) continue;   // a gap: no bar
        var yt = +y(top), yb = +y(bot);
        if (yb - yt < 1.2) yt = yb - 1.2;
        s += '<rect class="br' + (kind === 'range' && v <= 25 ? ' low' : '') + (kind === 'bars' && !(v > 0) ? ' zero' : '') + (sel === i ? ' sel' : '') + '" x="' + (i * bw + bw * 0.18).toFixed(1) + '" width="' + (bw * 0.64).toFixed(1) +
          '" y="' + yt.toFixed(1) + '" height="' + (yb - yt).toFixed(1) + '"/>';
      }
    }
    for (i = 0; i < n; i++) s += '<rect class="hit" data-act="hpick" data-c="' + id + '" data-i="' + i + '" x="' + (i * bw).toFixed(1) + '" width="' + bw.toFixed(1) + '" y="0" height="100"/>';
    var ro = sel !== undefined && sel < n ? '<b class="big">' + fmtv(sel) + '</b>' + esc(lab(n - 1 - sel)) : '';
    return { ro: ro, html: '<div class="chart' + (sel !== undefined ? ' pick' : '') + '"><span class="ymax">' + esc(fmtv(-1, max)) + '</span>' +
      '<svg viewBox="0 0 300 100" preserveAspectRatio="none" role="img" aria-label="' + esc(id) + ' chart">' + s + '</svg></div>' };
  }
  function hcard(icon, title, sum, c, left, right, src) {
    return '<section class="glass card hc' + (src ? ' src-' + src : '') + '"><h3>' + ic(icon, 20) + title + '</h3><p class="hro">' + (c.ro || sum) + '</p>' + c.html +
      '<div class="axis"><span>' + left + '</span><span>' + right + '</span></div></section>';
  }
  function historyView() {
    var socH = hpct(/^battery hourly log$/i), lo = hpct(/^battery daily lowest log$/i), hi = hpct(/^battery daily highest log$/i),
      solD = hlog(/^solar daily log$/i), solH = hlog(/^solar hourly log$/i);
    var sum = function (a) { return real(a).reduce(function (x, y) { return x + y; }, 0); };
    var whv = function (v) { return isFinite(v) ? wh(v) : 'No reading'; };
    var hour = function (k) { return k === 0 ? 'This hour' : k === 1 ? '1 hour ago' : k + ' hours ago'; };
    var h = '<header>' + back('home') + '<div class="hd"><h1>History</h1></div></header><main class="hist">';
    if (!socH.length && !lo.length && !hi.length && !solD.length && !solH.length) return h + '<section class="glass card"><p class="mut">No history yet. ' +
      'The unit reads it from the display every 15 minutes.</p></section></main>';
    var rev = function (a) { return a.slice().reverse(); }, pc = function (v) { return isFinite(v) ? Math.round(v) + '%' : 'No reading'; };
    if (socH.length) {
      var sh = rev(socH);
      var smin = Math.min.apply(null, real(socH)), smax = Math.max.apply(null, real(socH));
      h += hcard('battery', 'Battery, last 24 hours', smin === smax ? 'Steady at <b>' + pc(smin) + '</b>' : 'Lowest <b>' + pc(smin) + '</b>, highest <b>' + pc(smax) + '</b>',
        hchart('soch', 'line', sh, 100, hour, function (i, m) { return i < 0 ? '100%' : pc(sh[i]); }), sh.length > 1 ? (sh.length - 1) + ' hours ago' : '', 'Now');
    }
    if (lo.length || hi.length) {
      // Lowest and highest pair by day, gaps included, so a missing day never moves the others.
      var n = Math.max(lo.length, hi.length), l = [], u = [];
      for (var d = n - 1; d >= 0; d--) { l.push(d < lo.length ? lo[d] : NaN); u.push(d < hi.length ? hi[d] : NaN); }
      if (!hi.length) u = l.slice();
      // The display writes 0 for a day it had no reading. A 0 is dropped from either log, so a day
      // with no other reading is a gap, and a 0 lowest beside a real highest shows the highest
      // only. Neither counts toward "Lowest".
      var none = [];
      for (var z = 0; z < n; z++) {
        var zero = l[z] === 0 || u[z] === 0;
        if (l[z] === 0) l[z] = NaN;
        if (u[z] === 0) u[z] = NaN;
        none.push(zero && !isFinite(l[z]) && !isFinite(u[z]));
      }
      var day = function (k) { return k === 0 ? 'Yesterday' : (k + 1) + ' days ago'; }, low = Math.min.apply(null, real(l)), at = n - 1 - l.lastIndexOf(low);
      var span = function (i) {
        var a = l[i], b = u[i];
        if (none[i]) return 'No battery reading';
        if (!isFinite(a)) return isFinite(b) && lo.length ? 'Highest ' + pc(b) : pc(b);   // one of the two missing: say which
        if (!isFinite(b)) return hi.length ? 'Lowest ' + pc(a) : pc(a);
        return a === b ? pc(a) : pc(a) + ' to ' + pc(b);
      };
      h += hcard('battery', 'Battery, each day', isFinite(low) ? 'Lowest <b>' + pc(low) + '</b> ' + day(at).toLowerCase() : 'No daily lowest yet',
        hchart('socd', 'range', l, 100, day, function (i) { return i < 0 ? '100%' : span(i); }, u),
        n > 1 ? n + ' days ago' : '', 'Yesterday');
    }
    if (solD.length) {
      var sd = rev(solD), tot = sum(solD), mx = niceMax(Math.max.apply(null, real(solD)));
      var dday = function (k) { return k === 0 ? 'Today' : k === 1 ? 'Yesterday' : k + ' days ago'; };
      h += hcard('sun', 'Solar, each day', 'Today <b>' + whv(solD[0]) + '</b>' + (solD.length > 1 ? ', yesterday <b>' + whv(solD[1]) + '</b>' : '') +
        ', ' + real(solD).length + ' days <b>' + wh(tot) + '</b>',
        hchart('sold', 'bars', sd, mx, dday, function (i, m) { return i < 0 ? wh(m) : whv(sd[i]); }), sd.length > 1 ? (sd.length - 1) + ' days ago' : '', 'Today', 'solar');
    }
    if (solH.length) {
      var so = rev(solH), mh = niceMax(Math.max.apply(null, real(solH))), th = sum(solH);
      h += hcard('sun', 'Solar, last 24 hours', 'Total <b>' + wh(th) + '</b>',
        hchart('solh', 'bars', so, mh, hour, function (i, m) { return i < 0 ? wh(m) : whv(so[i]); }), so.length > 1 ? (so.length - 1) + ' hours ago' : '', 'Now', 'solar');
    }
    return h + '<p class="mut hnote">From the RedVision display, read every 15 minutes. Tap a column for its value.</p></main>';
  }
  /* --------------------------------------------------------------- loads */
  // The unit's own load split, "Load Split": total=8.70;mixed=2.10;3.6=4.00;...;steady=1;test=1;
  // test=1 while Step by step runs.
  function splitNow() { return parsePairs(txt(/^load split$/i), ';'); }
  function testing() { return splitNow().test === '1'; }
  // What each switch does in Step by step, the measured figures and the owner's items, from /auth/loads.
  var ld = null, ldAt = 0, ldBusy = false;
  var ldPick = {};              // Step by step: "module.output" -> the choice made here, before it starts
  var ldPower = '', ldWifi = '';  // the switch that powers the unit, and the Wi-Fi: a slot, "none" or not chosen yet
  var ldPump = '';              // the water pump switches run "one" pump, or "each" its own
  var ldReady = false;          // on to the page before it starts
  var ldAdd = {}, ldOwn = [];    // Add or measure: the switches picked, 'h' and 'w' too, and the names of other things without one
  var LDHEAT = { h: 'Heater', w: 'Hot water' };
  var ldItem = '';              // the one whose page is open: a switch, "~name" for an item, "*" for always on
  var ldHeat = null;            // what has a control of its own: 'h' a heater, 'w' hot water, 'hw' both
  var ldAsk = { done: {} };     // turning off by hand: has the owner finished, and which heaters were asked about
  var ldWarned = false;         // said that its time is nearly up
  var ldNames = null;           // what is always on, while the owner picks: name -> true
  var LDC = [['m', 'Measure'], ['f', 'Fridge or freezer'], ['b', 'Has its own battery'], ['p', 'Water pump'], ['k', 'Keep on'], ['l', 'Leave alone']];
  var ldAdding = null;           // the minutes just asked for, until the unit says they were added
  function loadLoads(then) {
    if (ldBusy) return;
    ldBusy = true; ldAt = Date.now();
    fetch('/auth/loads', { cache: 'no-store', credentials: 'same-origin' }).then(function (r) { if (!r.ok) throw new Error(); return r.json(); })
      .then(function (j) {
        ld = j; ldBusy = false; schedule();
        if (ldAdding && ldRunning() && ld.test.left > ldAdding.left) { say('Added ' + ldAdding.n + ' minutes.'); ldAdding = null; }
        else if (ldAdding && Date.now() - ldAdding.at > 3000) ldAdding = null;
        if (then) then();
      }, function () { ldBusy = false; });
  }
  function ldRunning() { return !!(ld && ld.test && ld.test.step !== 'done'); }
  setInterval(function () {
    var T = view === 'steps' && ldRunning() && isAdmin() && ld.test;
    if (!T || !T.ending) ldWarned = false;
    else if (!ldWarned) {   // the page isn't redrawn while a box has the keyboard
      ldWarned = true;
      if (/^(INPUT|SELECT|TEXTAREA)$/.test((document.activeElement || {}).tagName)) say('It stops in a minute unless you add more time.');
    }
    if (document.hidden || !(view === 'loads' || view === 'quick' || view === 'steps' || view === 'settings' && /^(loads|measure|load|startover|van)$/.test(spage))) return;
    if (Date.now() - ldAt >= (T && T.ending ? 1000 : view === 'steps' && ldRunning() ? 1500 : 8000)) loadLoads();
  }, 500);
  // Draws the page again even if nothing changed, so a button that waited for the unit works again.
  function ldRedraw() { root._last = ''; schedule(); }
  function ldAct(act, q, done, then) {
    return authPost(act === 'stop' ? '/auth/loads/stop' : '/auth/loads', 'do=' + act + (q || '')).then(function () {
      if (done) say(done);
      setTimeout(function () { ldRedraw(); ldBusy = false; loadLoads(then); }, 400);
    }, function (e) { ldAdding = null; ldRedraw(); say(e.message); if (e.status === 401 || e.status === 403) loadAuth(); });
  }
  var LDWHY = {
    link: 'Not connected to the display. Connect, then try again.',
    no_load: 'The display isn\'t sending any load readings.',
    storage_mode: 'RedVision is in Storage mode. Change it to Touring first.',
    storage_profile: 'The storage profile is on. Turn it off first.',
    master: 'Master power is off. Turn it on first.',
    not_reported: 'Some switches haven\'t reported yet. Wait a minute, then try again.',
    choices: 'Choose what happens to each switch first.',
    power: 'Set the switch that powers this unit to Keep on.',
    wifi: 'Set the switch that powers your Wi-Fi to Keep on.',
    pump: 'Say if there is one water pump or more.',
    running: 'It is already running.',
    flash: 'The unit couldn\'t save. Restart it, then try again.'
  };
  var LDSTOP = {
    stop: 'Stopped early.', time: 'Out of time.', link: 'It lost the display.', no_load: 'The load readings stopped.', master: 'Master power went off.',
    storage_mode: 'RedVision went into Storage mode.', not_reported: 'The switches stopped reporting.', restart: 'The unit restarted.', 'switch': 'A switch didn\'t turn off.'
  };
  var LDHOLD = {
    n: 'has just come on, so this updates in 10 minutes.',
    s: 'has no settled figure yet, so this isn\'t updating.',
    b: 'is on, so this isn\'t updating.',
    f: 'is on, so this isn\'t updating.'
  };
  var LDWAIT = {
    link: 'Waiting for the display to connect.', storage_mode: 'Waiting for RedVision to leave Storage mode.',
    master: 'Waiting for master power to come on.', not_reported: 'Waiting for the switches to report.'
  };
  // A switch's name and icon from "module.output".
  function ldSw(k) {
    var hit = allSwitches().filter(function (x) { return slotOf(x.cfg) === k; })[0];
    return hit || { name: 'Module ' + k.replace('.', ' Output '), icon: 'power', cfg: 'Module ' + k.replace('.', ' Output ') };
  }
  function ldKeys() {
    return Object.keys((ld && ld.loads) || {}).sort(function (a, b) { return ldSw(a).name.localeCompare(ldSw(b).name, undefined, { numeric: true }) || a.localeCompare(b); });
  }
  // What a switch is set to do: chosen here, saved before, or suggested for a light. Others are the
  // owner's to choose.
  function ldChoice(k) {
    var c = ldPick[k] || (ld.loads[k].c !== 'n' ? ld.loads[k].c : '');
    if (c) return { c: c };
    return /\b(lights?|lamps?)\b/i.test(ldSw(k).name) ? { c: 'm', s: true } : { c: '' };
  }
  function amps(a) { return a.toFixed(a < 0.095 ? 2 : 1) + ' A'; }
  function ldHead(to, title, sub) {
    return '<header>' + back(to) + '<div class="hd"><h1>' + title + '</h1>' + (sub ? '<span class="chip">' + sub + '</span>' : '') + '</div></header><main class="pg">';
  }
  function ldCard(h, warn) { return '<section class="glass card' + (warn ? ' lwarn' : '') + '">' + h + '</section>'; }
  function ldBtn(act, label, cls, off) { return '<button class="b' + (cls ? ' ' + cls : '') + '" data-act="ld" data-n="' + act + '"' + (off ? ' disabled' : '') + '>' + label + '</button>'; }
  // In its last minute: more time, or it stops.
  function ldMore(T) {
    return ldCard('<h3>' + ic('alert', 20) + 'Need more time?</h3><p class="huge">' + T.left + ' seconds left</p>' +
      '<div class="row">' + ldBtn('more5', '5 more minutes', '', ldAdding) + ldBtn('more10', '10 more minutes', 'acc', ldAdding) + '</div>', true);
  }
  function ldRow(icon, name, sub, a, note) {
    return '<div class="lrow">' + ic(icon, 20) + '<span>' + esc(name) + (sub ? '<small class="ln">' + sub + '</small>' : '') + '</span>' + (a ? '<b>' + a + '</b>' : '') + (note ? '<em>' + note + '</em>' : '') + '</div>';
  }
  // Learned so far: what it has from everyday use, and what is left.
  function quickView() {
    var L = learnedLoads(), S = splitNow(), left = '', got = '', n = 0, all = 0;
    allSwitches().forEach(function (x) {
      var k = slotOf(x.cfg);
      if (!k || !x.shown) return;
      all++;
      if (L[k]) { n++; got += ldRow(x.icon, x.name, '', amps(L[k].a), ldFrom(k)); }
      else left += ldRow(x.icon, x.name, '', '', 'Not yet');
    });
    var h = ldHead('settings/loads', 'Learned so far', n + ' of ' + all + ' learned');
    if (left) h += ldCard('<h3>' + ic('bolt', 20) + (linkOk() && S.total ? '<span>' + amps(+S.total) + '</span>' : '<span>--</span>') +
      tip('Turn one on for 20 seconds, then off. It learns while this says Steady.') + (linkOk() && S.total ? ldTag(S.steady, 'Steady', 'Jumping') : '') + '</h3>' + left);
    if (got) h += ldCard(got);
    return h + '</main>';
  }
  // What a water pump draws with a tap open, once measured.
  function ldPumpOf(k) { var x = ld && ld.loads && ld.loads[k]; return x && x.c === 'p' && x.p ? x.p : 0; }
  // m: 1 for the starting figure, 2 for the settled one, which is the one shown except for a fridge.
  function ldFrom(k) {
    var x = ld && ld.loads && ld.loads[k];
    return x && x.m & (x.s !== undefined && !x.f ? 2 : 1) ? 'Measured' : 'Learned';
  }
  // The figure to show for a switch, or undefined.
  function ldFig(k) { var x = ld.loads[k]; return x.s !== undefined && !x.f ? x.s : x.a; }
  // Do the water pump switches run one pump?
  function pumpAsk() {
    return ldCard('<h3>' + ic('pump', 20) + '<span>One pump or more?</span>' + tip('Some have one pump and a switch for each tank. It\'s then measured once.') + '</h3><select class="wide' + (ldPump ? '' : ' w') + '" data-ld="pump" aria-label="One pump or more?">' +
      (ldPump ? '' : '<option value="" selected>Choose</option>') + [['one', 'One pump for all'], ['each', 'One each']].map(function (o) { return '<option value="' + o[0] + '"' + (o[0] === ldPump ? ' selected' : '') + '>' + o[1] + '</option>'; }).join('') + '</select>');
  }
  var LDFRIDGE = '<p class="mut">To ensure a good baseline, if you have a fridge it will be turned off while it runs.</p>';
  var LDSAFE = '<p class="mut">Things turn on by themselves. Stay nearby, and make sure nobody is working on the electrics.</p>';
  function ldWhy() { return ld && ld.refused && own(LDWHY, ld.refused) ? ldCard('<p>' + LDWHY[ld.refused] + '</p>', true) : ''; }
  // Has the first run got as far as anything measured?
  function ldItems() { return ((ld && ld.items) || []).filter(function (i) { return !i.always; }); }
  function ldGot() { return ldKeys().filter(function (k) { return ld.loads[k].m; }).length + ldItems().filter(function (i) { return i.a !== undefined; }).length; }
  function ldTodo() { return ldKeys().filter(function (k) { return /[mbp]/.test(ld.loads[k].c) && !ld.loads[k].m; }).length; }
  function ldBegun() { return !!(ld && ld.power && ld.wifi && (ldGot() || ld.saved_base !== undefined)); }
  // What Step by step couldn't put back, for the admin.
  function ldLeft() {
    if (!ld || ldRunning()) return '';
    var h = [['left_off', 'Still off', 'Off'], ['left_on', 'Still on', 'On']].map(function (g) {
      var v = ld[g[0]];
      return v && v.length ? '<h3>' + ic('alert', 20) + '<span>' + g[1] + '</span>' + tip('The switch didn\'t respond. Try it here or at the display.') + '</h3>' + v.map(function (k) { var x = ldSw(k); return ldRow(x.icon, x.name, '', '', g[2]); }).join('') : '';
    }).join('');
    return h && ldCard(h + ldBtn('seen', 'Dismiss', 'wide'), true);
  }
  function ldStarts() { ldOwn = []; ldAdd = {}; ldReady = false; ldNames = ldHeat = null; ldAsk = { done: {} }; }
  // Settings, Your van, Loads, Add or measure: pick some, then the same start as a first run.
  function addCard() {
    if (!ld) return '<p class="mut wait">Loading...</p>';
    if (ldRunning() || !ldBegun()) return loadsCard();
    if (!ldPump) ldPump = ld.pump || '';
    var n = ldOwn.length, ask = 0, pick = '', done = '', pumps = 0;
    var row = function (act, k, icon, name, sub, a, note, on) {
      return '<button class="lrow" data-act="' + act + '" data-n="' + esc(k) + '"' + (on === undefined ? '' : ' aria-pressed="' + on + '"') + '>' + ic(icon, 20) + '<span>' + esc(name) + (sub ? '<small class="ln">' + sub + '</small>' : '') + '</span>' + (a ? '<b>' + a + '</b>' : '') + (note ? '<em' + (note === 'What is it?' ? ' class="w"' : '') + '>' + note + '</em>' : '') +
        (on === undefined ? ic('next', 18) : '<i class="lpick' + (on ? ' on' : '') + '">' + (on ? ic('check', 15) : '') + '</i>') + '</button>';
    };
    ldKeys().forEach(function (k) {
      var x = ldSw(k), d = ld.loads[k], a = ldFig(k), on = !!ldAdd[k];
      if (d.c === 'p') pumps++;
      if (on && /[mbp]/.test(d.c)) n++; else on = false;
      if (d.c === 'n') { ask++; pick += row('lditem', k, x.icon, x.name, '', '', 'What is it?'); }
      else if (/[mbp]/.test(d.c) && (!d.m || on)) pick += row('ldpick', k, x.icon, x.name, '', '', d.m ? 'Measured' : 'Not measured', on);
      else done += row('lditem', k, x.icon, x.name, d.w ? 'Comes on with another switch' : ldPumpOf(k) ? amps(ldPumpOf(k)) + ' with a tap open' : '', a !== undefined ? amps(a) : '', d.now !== undefined ? 'Changed?' : d.c === 'k' ? 'Keep on' : d.c === 'l' ? 'Left alone' : a !== undefined ? ldFrom(k) : 'Not measured');
    });
    var items = ldItems(), names = items.map(function (i) { return i.name; }).filter(function (o) { return !ldHeatKey(o); });
    ['h', 'w'].forEach(function (k) {
      var o = LDHEAT[k], it = items.filter(function (i) { return i.name === o; })[0], on = !!ldAdd[k];
      if (on) n++;
      if (on || !it || it.a === undefined) pick += row('ldpick', k, 'fire', o, '', '', 'Own control', on);
      else done += row('lditem', '~' + o, 'fire', o, '', amps(it.a), 'Measured');
    });
    ldOwn.filter(function (o) { return names.indexOf(o) < 0; }).concat(names).forEach(function (o) {
      var it = items.filter(function (i) { return i.name === o; })[0], on = ldOwn.indexOf(o) >= 0;
      if (on || !it || it.a === undefined) pick += row('ldpick', '~' + o, 'fan', o, '', '', 'No switch', on);
      else done += row('lditem', '~' + o, 'fan', o, '', amps(it.a), 'Measured');
    });
    if (ld.saved_base !== undefined) done += row('lditem', '*', 'bolt', 'Always on', '', amps(ld.saved_base), 'Saved');
    return ldWhy() + ldCard('<h3>' + ic('list', 20) + 'Pick what to measure</h3>' + pick + '<p class="lab">Something without a switch</p><div class="row ladd"><input id="ldown" maxlength="24" autocomplete="off" placeholder="Such as Roof fan" value="' + esc(edit.ldown || '') + '">' + ldBtn('addown', 'Add') + '</div>') +
      (pumps > 1 && !ld.pump ? pumpAsk() : '') +
      ldCard('<h3>' + ic('alert', 20) + 'Before you start</h3>' + LDFRIDGE + LDSAFE +
        (ldAdd.h || ldAdd.w ? '<p class="lab">' + (ldAdd.h && ldAdd.w ? 'Have your heater and hot water running.' : ldAdd.h ? 'Have your heater running.' : 'Have your hot water running.') + '</p>' : '') + ldBtn('startadd', n ? 'Start with ' + n + ' picked' : 'Start', 'wide acc', !n || ask || pumps > 1 && !ldPump)) +
      (done ? ldCard('<h3>' + ic('check', 20) + 'Done</h3>' + done) : '');
  }
  // One that is done: its figure, what it is, and measuring it again.
  function itemTitle() { return ldItem === '*' ? 'Always on' : ldItem.charAt(0) === '~' ? ldItem.slice(1) : ldItem ? ldSw(ldItem).name : 'Add or measure'; }
  function itemCard() {
    if (!ld || !ldItem || ldRunning() || !ldBegun()) return addCard();
    var k = ldItem, fig = function (icon, a, tag) { return ldCard('<h3>' + ic(icon, 20) + '<span>' + a + '</span>' + (tag ? '<span class="ltag">' + tag + '</span>' : '') + '</h3>'); };
    if (k === '*') {
      var hold = /^(\d+\.\d+)([nsbf])$/.exec(splitNow().hold || '');
      return fig('bolt', ld.saved_base !== undefined ? amps(ld.saved_base) : '--', ld.saved_base !== undefined ? 'Saved' : '') +
        ldCard(((ld.items || []).filter(function (i) { return i.always; }).map(function (i) { return '<div class="lrow"><span translate="no">' + esc(i.name) + '</span><button class="lx" data-act="ldname" data-n="' + esc(i.name) + '" aria-label="Remove">&times;</button></div>'; }).join('') || '<p class="mut">No names saved.</p>') +
          (hold ? '<p class="mut"><b translate="no">' + esc(ldSw(hold[1]).name) + '</b> <span>' + LDHOLD[hold[2]] + '</span></p>' : ''));
    }
    if (k.charAt(0) === '~') {
      var it = ldItems().filter(function (i) { return i.name === k.slice(1); })[0];
      if (!it) return addCard();
      return fig(ldHeatKey(it.name) ? 'fire' : 'fan', it.a !== undefined ? amps(it.a) : '--', 'Measured') + ldCard(ldBtn('pickit', 'Pick it to measure again', 'wide acc') + ldBtn('unname', 'Remove', 'wide'));
    }
    var d = ld.loads[k], a = d && ldFig(k), x = ldSw(k), feeds = ld.power === k ? 'Powers this unit' : ld.wifi === k ? 'Powers your Wi-Fi' : '';
    if (!d) return addCard();
    var h = ldCard('<h3>' + ic(x.icon, 20) + '<span>' + (a !== undefined ? amps(a) : '--') + '</span>' + (a !== undefined ? '<span class="ltag">' + ldFrom(k) + '</span>' : '') + '</h3>' +
      (d.s !== undefined && d.a !== undefined && !d.f && Math.abs(d.s - d.a) >= 0.2 ? '<p class="mut">' + amps(d.a) + ' when it starts</p>' : '') + (ldPumpOf(k) ? '<p class="mut">' + amps(ldPumpOf(k)) + ' with a tap open</p>' : ''));
    if (d.now !== undefined) h += ldCard('<p class="lab">Lately it draws about ' + amps(d.now) + '</p><div class="row"><button class="b" data-act="ldkeep" data-n="' + k + '">Keep ' + amps(d.was) + '</button><button class="b acc" data-act="lduse" data-n="' + k + '">Use ' + amps(d.now) + '</button></div>');
    h += ldCard('<h3><span>What is it?</span>' + ldTip() + '</h3>' + (feeds ? '<p class="mut">' + feeds + '</p>' : '<select class="wide' + (d.c === 'n' ? ' w' : '') + '" data-ld="' + k + '" aria-label="What is it?">' + (d.c === 'n' ? '<option value="" selected>Choose</option>' : '') +
      LDC.map(function (c) { return '<option value="' + c[0] + '"' + (c[0] === d.c ? ' selected' : '') + '>' + c[1] + '</option>'; }).join('') + '</select>') +
      (d.c === 'b' ? '<p class="mut">Have it on, with its battery full.</p>' : '') +
      (/[mbp]/.test(d.c) ? ldBtn('pickit', d.m ? 'Pick it to measure again' : 'Pick it to measure', 'wide acc') : ''));
    if (a !== undefined) h += ldCard(ldBtn('forgetit', 'Forget this figure', 'wide'));
    return h;
  }
  function overCard() {
    if (!ld) return '<p class="mut wait">Loading...</p>';
    if (ldRunning()) return loadsCard();
    return ldCard('<button class="b wide" data-act="loadsrelearn">Forget learned figures</button>' + (ld.saved_base !== undefined ? ldBtn('auto', 'Work out always on again', 'wide') : '') + ldBtn('clear', 'Forget everything', 'wide'));
  }
  function ldTip() { return tip(['Measure: turned on, then off, to see what it draws.', 'Fridge or freezer: off while it runs.', 'Has its own battery: goes off last.', 'Water pump: runs when you open a tap.', 'Keep on and Leave alone: never switched. Leave alone heaters, inverters, anything that moves, and pumps that don\'t stop by themselves.']); }
  // Step by step.
  function stepsView() {
    if (!ld) return ldHead('settings/loads', 'Step by step', 'Beta') + '<p class="mut wait">Loading...</p></main>';
    if (ldRunning() && !isAdmin()) return ldHead('home', 'Step by step', 'Beta') + ldCard('<p class="mut">Sign in as admin to carry on.</p><div class="row">' + (level() >= 2 && ld.test.step !== 'restore' ? ldBtn('stop', 'Stop') : '') + '<button class="b acc" data-act="view" data-n="settings">Sign in</button></div>') + '</main>';
    if (!isAdmin()) return ldHead('home', 'Step by step', 'Beta') + ldCard('<p class="mut">Nothing is being measured now.</p>') + '</main>';
    if (ld.test) return stepRun(ld.test);
    if (!ldPower) ldPower = ld.power || '';
    if (!ldWifi) ldWifi = ld.wifi || '';
    if (!ldPump) ldPump = ld.pump || '';
    var why = ldWhy(), ks = ldKeys(), has = {}, todo = 0;
    ks.forEach(function (k) { var c = ldChoice(k).c; if (c) has[c] = (has[c] || 0) + 1; else todo++; });
    var bad = [ldPower, ldWifi].some(function (k) { return !k || k !== 'none' && (!ld.loads[k] || ldChoice(k).c !== 'k'); });
    if (has.p > 1 && !ldPump) bad = true;
    if (ldReady && !todo && !bad) {
      return '<header><button class="orb" data-act="ld" data-n="back" aria-label="Back">' + ic('back', 22) + '</button><div class="hd"><h1>Before you start</h1></div></header><main class="pg">' + why + ldCard(
        (has.b ? ldRow('battery', 'Batteries are full') : '') + ldRow('wifi', 'You\'re on the same Wi-Fi as the unit') + (has.p ? ldRow('water', 'Taps are closed, and one is close by') : '')) +
        ldCard(LDFRIDGE + LDSAFE + '<div class="row">' + ldBtn('back', 'Cancel') + ldBtn('start', 'Start', 'acc') + '</div>', true) + '</main>';
    }
    var h = ldHead('settings/loads', 'Your switches', 'Beta') + why;
    if (!ks.length) return h + ldCard('<p class="mut">No switches found yet. Connect to the display first.</p>') + '</main>';
    var rowsH = '';
    ks.forEach(function (k) {
      var x = ldSw(k), c = ldChoice(k);
      rowsH += '<div class="lrow">' + ic(x.icon, 20) + '<span>' + esc(x.name) + (c.s ? '<small class="ln">Suggested</small>' : '') + '</span><select data-ld="' + k + '" aria-label="' + esc(x.name) + '"' + (c.c ? '' : ' class="w"') + '>' +
        (c.c ? '' : '<option value="" selected>Choose</option>') + LDC.map(function (o) { return '<option value="' + o[0] + '"' + (o[0] === c.c ? ' selected' : '') + '>' + o[1] + '</option>'; }).join('') + '</select></div>';
    });
    h += ldCard('<h3>' + ic('list', 20) + '<span>What is each one?</span>' + ldTip() + '</h3><p class="mut">Leave alone heaters, inverters and anything that moves.</p>' + rowsH);
    var which = function (id, q, v) {
      return '<p class="lab">' + q + '</p><select class="wide' + (v ? '' : ' w') + '" data-ld="' + id + '" aria-label="' + q + '">' + (v ? '' : '<option value="" selected>Choose</option>') +
        '<option value="none"' + (v === 'none' ? ' selected' : '') + '>None of these switches</option>' +
        ks.map(function (k) { return '<option value="' + k + '"' + (k === v ? ' selected' : '') + '>' + esc(ldSw(k).name) + '</option>'; }).join('') + '</select>';
    };
    if (has.p > 1) h += pumpAsk();
    var hv = ldHeat === null ? ld.heating || '' : ldHeat;
    h += ldCard('<h3>' + ic('fire', 20) + '<span>Do you have these?</span>' + tip('Only if you turn it on and off at its own control. If one unit does both, choose Heater.') + '</h3>' + [['h', 'Heater'], ['w', 'Hot water']].map(function (o) {
      var on = hv.indexOf(o[0]) >= 0;
      return '<div class="lrow"><span>' + o[1] + '</span><select data-ld="heat' + o[0] + '" aria-label="' + o[1] + '"><option value="n"' + (on ? '' : ' selected') + '>No</option><option value="y"' + (on ? ' selected' : '') + '>Yes</option></select></div>';
    }).join(''));
    h += ldCard('<h3>' + ic('shield', 20) + '<span>Keep these on</span>' + tip('Alarms and medical gear too.') + '</h3>' +
      which('power', 'Which switch powers this Openarc unit?', ldPower) + which('wifi', 'Which switch powers your Wi-Fi?', ldWifi) +
      (todo ? '<p class="warnt">' + todo + (todo > 1 ? ' switches still to choose' : ' switch still to choose') + '</p>' : '') +
      ldBtn('next1', 'Next', 'wide acc', todo || bad));
    return h + '</main>';
  }
  var LDRES = { s: 'Too small', u: 'Not clear', x: 'Didn\'t switch', t: 'Someone used it', r: 'Not back on', k: 'Skipped' };
  function ldResults(T) {
    return (T.results || []).map(function (r) {
      var x = r.o ? ldSw(r.o) : { name: r.name, icon: ldHeatKey(r.name) ? 'fire' : 'fan' };
      return ldRow(x.icon, x.name, r.p ? 'With a tap open' : r.w ? 'Another switch comes on with it' : '', r.a !== undefined && r.r === 'o' ? amps(r.a) : '', r.r === 'o' ? 'Measured' : LDRES[r.r] || '');
    }).join('');
  }
  function ldTag(ok, yes, no) { return '<span class="ltag' + (ok ? '' : ' w') + '">' + (ok ? yes : no) + '</span>'; }
  // The heaters to ask about. In a run for a few things, only the ones picked.
  function ldHeating() {
    var T = ld.test || {}, v = T.adding ? (T.add || '').split(',') : ld.heating || '';
    return ['h', 'w'].filter(function (k) { return v.indexOf(k) >= 0; }).map(function (k) { return LDHEAT[k]; });
  }
  // 'h' or 'w' for the name of a heater or hot water.
  function ldHeatKey(name) { return ['h', 'w'].filter(function (k) { return LDHEAT[k] === name; })[0] || ''; }
  // A typed name, with those two written one way so each stays one thing.
  function ldTyped(name) { return ['h', 'w'].map(function (k) { return LDHEAT[k]; }).filter(function (n) { return n.toLowerCase() === name.toLowerCase(); })[0] || name; }
  // The next heater to ask about: one not asked about yet, or one that didn't measure and may still be on.
  function ldHeater() {
    var rs = (ld.test || {}).results || [], res = function (n) { return rs.filter(function (r) { return !r.o && r.name === n; })[0]; };
    var n = ldHeating().filter(function (x) { var r = res(x); return !ldAsk.done[x] && (!r || /[su]/.test(r.r)); })[0];
    return n ? { n: n, r: (res(n) || {}).r || '' } : null;
  }
  // Is this switch part of the run?
  function ldIn(T, k) { return !T.adding || (T.add || '').split(',').indexOf(k) >= 0; }
  // How many of the picked ones are still to measure at the baseline. Heaters and things with their own battery are done by then.
  function ldPicks(T) {
    var a = (T.add || '').split(',').filter(function (k) { return /^\d/.test(k) && (ld.loads[k] || {}).c !== 'b'; }).length;
    var m = (T.results || []).filter(function (r) { return !r.o && !ldHeatKey(r.name); }).length;
    return a + (/own/.test(T.add) ? Math.max(0, ldOwn.length - m) : 0);
  }
  // The baseline. When adding, it is checked against the last one first.
  function stepBase(T, now, row, stop) {
    var wait = '<p class="mut wait">Waiting for 30 steady seconds.</p>';
    if (!ldNames) { ldNames = {}; (ld.items || []).forEach(function (i) { if (i.always) ldNames[i.name] = true; }); }
    var bb = T.base_block, kept = function (k) { return (ld.loads[k] || {}).c === 'k'; }, says = function (k, t) { return '<p><b translate="no">' + esc(ldSw(k).name) + '</b> <span>' + t + '</span></p>'; }, why = '';
    var cold = bb && ((ld.loads[bb] || {}).f || ldChoice(bb).c === 'f');
    if (cold) why = says(bb, 'is still on. Turn it off.');
    else if (T.extra || T.gone) why = (T.extra || []).map(function (k) { return says(k, kept(k) ? 'is on, but wasn\'t last time.' : 'is on, but wasn\'t last time. Turn it off.'); }).join('') + (T.gone || []).map(function (k) { return says(k, 'was on last time. Turn it on.'); }).join('') + '<p>Or save it as it is now.</p>';
    else if (bb && T.adding) why = says(bb, 'is on, and its draw isn\'t known. Save it as it is now.');
    else if (bb) why = says(bb, kept(bb) ? 'is on, and its draw isn\'t known. Carry on without saving.' : 'is still on, and its draw isn\'t known. Turn it off, or carry on without saving.');
    else if (T.adding && T.ready && !T.go && T.base === undefined) why = '<p>Save it as it is now.</p>';
    var block = why ? ldCard(why, true) : '';
    var chips = function (all) { return '<div class="lchips">' + all.map(function (n) { return '<button class="' + (ldNames[n] ? 'on' : '') + '" data-act="ldchip" data-n="' + esc(n) + '" aria-pressed="' + !!ldNames[n] + '">' + esc(n) + '</button>'; }).join('') + '</div>'; };
    var n = ldPicks(T), go = n ? 'Measure my ' + n : 'Carry on';
    if (T.adding && !T.ready) return (cold ? block : '') + ldCard('<h3>' + ic('bolt', 20) + 'Checking the baseline</h3><p class="huge">' + now + '</p>' + wait + row(stop, ''));
    if (T.adding && T.base !== undefined) {
      var base = Math.max(0, T.base), figs = '<p class="hro"><b class="big">' + amps(base) + '</b><span>Last time ' + amps(T.was) + '</span></p>', d = T.base - T.was;
      if (T.same) return ldCard('<h3>' + ic('check', 20) + 'Baseline confirmed</h3>' + figs + row(stop, ldBtn('next', go, 'acc')));
      if (d > 0) return ldCard('<h3>' + ic('alert', 20) + amps(d) + ' more than last time</h3>' + figs + '<p class="mut">Is something still on? Turn it off.</p>' +
        '<p class="lab">Or is it new, and always on?</p><input id="ldadd" maxlength="24" autocomplete="off" placeholder="Name, such as Camera" value="' + esc(edit.ldadd || '') + '">' + row(stop, ldBtn('base', 'Save ' + amps(base), 'acc')), true) + block;
      return ldCard('<h3>' + ic('alert', 20) + amps(-d) + ' less than last time</h3>' + figs + '<p class="mut">Is something always on turned off? Turn it back on.</p>' +
        '<p class="lab">Or is one of these gone for good?</p>' + chips(Object.keys(ldNames)) + row(stop, ldBtn('base', 'Save ' + amps(base), 'acc')), true) + block;
    }
    var all = ['Router', 'Cameras', 'Toilet fan'];
    Object.keys(ldNames).forEach(function (x) { if (all.indexOf(x) < 0) all.push(x); });
    return ldCard('<h3>' + ic('bolt', 20) + '<span>Always on</span>' + tip('What your system uses with everything else off.') + '</h3><p class="huge">' + now + '</p>' + (T.ready ? '' : wait)) + block +
      ldCard('<p class="lab">What\'s still on?</p>' + chips(all) + '<div class="row ladd"><input id="ldadd" maxlength="24" autocomplete="off" placeholder="Something else" value="' + esc(edit.ldadd || '') + '">' + ldBtn('addname', 'Add') + '</div>' +
        (T.adding && !T.go ? row(stop, ldBtn('base', 'Save ' + now, 'acc', !T.ready || cold)) : row(ldBtn('next', bb ? 'Carry on' : 'Skip', '', !T.go), ldBtn('base', 'Save ' + now, 'acc', !T.ready || bb && !T.adding)))) + (T.adding && !T.go ? '' : row(stop, ''));
  }
  function stepRun(T) {
    if (!/^(hand_off|heater)$/.test(T.step)) ldAsk = { done: {} };
    var s = T.step, h, x = T.item ? ldSw(T.item) : null, now = T.load !== undefined ? amps(T.load) : '--', c = ld.loads;
    var no = /^(off|hand_off|heater|battery)$/.test(s) ? 1 : s === 'base' ? 2 : /^(items|hand|pump)/.test(s) ? 3 : 4;
    h = ldHead('settings/loads', ['', 'Turn things off', 'Baseline', 'One at a time', 'Finish'][no], no < 4 && !T.ending ? (T.left >= 120 ? Math.floor(T.left / 60) + ' min left' : 'Under 2 min left') : '') +
      '<div class="lsteps">' + [1, 2, 3, 4].map(function (i) { return '<i' + (i <= no ? ' class="on"' : '') + '></i>'; }).join('') + '</div>';
    var stop = no < 4 ? ldBtn('stop', 'Stop') : '', go = function (act, label, off) { return ldBtn(act, label, 'acc', off); };
    var row = function (a, b) { return a || b ? '<div class="row">' + a + b + '</div>' : ''; };
    var meter = '<div class="lmeter"><i style="width:' + Math.min(100, T['for'] / 0.3).toFixed(0) + '%"></i></div>', secs = Math.max(0, 30 - T['for']) + ' seconds to go';
    // One item's own figure, only while it's on. Everything else is the total, and says so.
    var total = '<p class="mut"><span>Total load</span> <b>' + now + '</b></p>', adds = T.adds !== undefined ? '<p class="huge">+' + amps(T.adds) + '</p>' : total, settle = '<p class="mut wait">Waiting for the load to settle.</p>';
    var doneList = T.results.length ? ldCard('<p class="lab">Done</p>' + ldResults(T)) : '';
    if (T.ending && no < 4) h += ldMore(T);
    if (s === 'off' || s === 'hand_off') {
      var list = '';
      ldKeys().forEach(function (k) {
        if (!/[mfbp]/.test(c[k].c)) return;
        var y = ldSw(k), isUp = isOn(ents['switch/' + y.cfg]), b = c[k].c === 'b' && ldIn(T, k);
        list += ldRow(y.icon, y.name, b && s === 'hand_off' ? isUp ? 'Leave it on' : 'Turn it on, battery full' : '', '', b && isUp ? 'Goes last' : isUp ? 'Waiting' : 'Off');
      });
      if (s === 'hand_off') {
        var q = ldHeater(), hgo = function (act, label, off) { return go(act, label, off).replace(' data-act', ' data-h="' + esc(q.n) + '" data-act'); };
        // A double tap must not answer the next question too.
        if (ldAsk.hand && ldAsk.q !== (q ? q.n + q.r : '')) { ldAsk.q = q ? q.n + q.r : ''; ldAsk.at = Date.now(); }
        if (!ldAsk.hand) h += ldCard('<h3><span>Turn off the rest by hand</span>' + tip('Anything without a switch, such as a fan, a charger or a fridge. Leave any router, alarm or medical gear on.') + '</h3>' +
          (q ? '<p class="mut">' + (ldHeating().length > 1 ? 'Leave your heater and hot water for now.' : q.n === LDHEAT.h ? 'Leave your heater for now.' : 'Leave your hot water for now.') + '</p>' : '') + row(stop, go(q ? 'handdone' : 'next', 'They\'re off')));
        else if (q && q.r) h += ldCard('<h3>' + ic('fire', 20) + esc(q.n) + ldTag(0, '', LDRES[q.r]) + '</h3><p class="lab">Is it still on?</p>' +
          (T.ready ? '' : settle) + row(hgo('heatoff', 'No').replace(' acc', ''), hgo('heater', 'Measure it again', !T.ready))) + row(stop, '');
        else if (q) h += ldCard('<h3>' + ic('fire', 20) + '<span>' + esc(q.n) + '</span>' + tip('The load can jump for a few minutes while it starts. Tap Yes once it\'s heating normally.') + '</h3><p class="lab">Is it running now?</p>' +
          (T.ready ? '' : settle) + row(hgo('heatoff', 'No, it\'s off').replace(' acc', ''), hgo('heater', 'Yes, measure it', !T.ready))) + row(stop, '');
        else if (Date.now() - ldAsk.sent < 3000) h += ldCard('<p class="mut wait">Carrying on.</p>');   // no button under a double tap
        else h += ldCard('<p class="lab">Is everything off?</p>' + row(stop, go('next', 'Carry on')));
      }
      h += ldCard('<h3>' + ic('bolt', 20) + '<span><span>Total load</span> ' + now + '</span>' + (s === 'off' ? '<span class="ltag">Turning off</span>' : '') + '</h3>' + list + (s === 'off' ? row(stop, '') : '')) + doneList;
    } else if (s === 'heater') {
      ldAsk.hand = true;
      ldAsk.q = '';
      h += ldCard('<h3>' + ic('fire', 20) + esc(T.name || '') + ldTag(T.ready, 'Steady', 'Settling') + '</h3>' + total + '<p class="mut">Turn it off at its own control. Wait for any fan to stop.</p>' +
        row(ldBtn('skip', 'Skip'), go('next', 'It has stopped', !T.ready)) + row(stop, ''));
    } else if (/^(battery|items|pump)$/.test(s) && !x) {  // nothing left in this step
      h += ldCard('<p class="mut wait">Carrying on.</p>' + row(stop, '')) + doneList;
    } else if (s === 'battery') {
      h += ldCard('<h3>' + ic(x.icon, 20) + esc(x.name) + '</h3>' + total + settle + row(stop, ''));
    } else if (s === 'base') h += stepBase(T, now, row, stop);
    else if (s === 'items') {
      var run = T.stage === 'running';
      h += ldCard('<h3>' + ic(x ? x.icon : 'bolt', 20) + (x ? esc(x.name) : '') + '<span class="ltag">' + (run ? 'Measuring' : T.stage === 'rest' ? 'Waiting' : 'Checking') + '</span></h3>' + adds +
        (run ? meter + '<p class="mut">' + secs + '</p>' : settle) + row(ldBtn('skip', 'Skip', '', !/^(going_on|running)$/.test(T.stage)), stop));
      var did = {}, next = '';
      T.results.forEach(function (r) { if (r.o && !r.p) did[r.o] = 1; });
      ldKeys().forEach(function (k) { if (/[mp]/.test(c[k].c) && ldIn(T, k) && !did[k] && k !== T.item) next += ldRow(ldSw(k).icon, ldSw(k).name); });
      if (next) h += ldCard('<p class="lab">Next</p>' + next);
      h += doneList;
    } else if (/^pump/.test(s)) {
      h += ldCard('<h3>' + ic(x ? x.icon : 'pump', 20) + '<span>' + (x ? esc(x.name) : 'Water pump') + '</span>' + (s === 'pump_on' && ld.pump === 'one' ? tip('This measures the pump for all its switches. If this tank is empty, tap Skip.') : '') + '</h3>' + adds +
        (s === 'pump_run' ? meter + '<p class="mut">' + secs + '. Leave the tap open.</p>' : s === 'pump_on' ? T.ready ? '<p class="lab">Open a cold tap all the way</p>' : settle : s === 'pump_back' ? '<p class="lab">Close the tap</p>' : settle) +
        row(s !== 'pump' ? ldBtn('skip', 'Skip') : '', s === 'pump_on' ? go('next', 'The tap is open', !T.ready) : s === 'pump_back' ? go('next', 'The tap is closed') : '') + row(stop, '')) + doneList;
    } else if (s === 'hand') {
      var got = {}, left;
      T.results.forEach(function (r) { if (!r.o) got[r.name] = 1; });
      left = ldOwn.filter(function (n) { return !got[n]; });
      h += ldCard('<h3>' + ic('fan', 20) + '<span>Anything without a switch?</span>' + tip('Things that come and go, like a roof fan or a charger.') + '</h3>' +
        left.map(function (n) { return '<button class="lrow" data-act="ldhand" data-n="' + esc(n) + '">' + ic('fan', 20) + '<span>' + esc(n) + '</span><em>Measure</em>' + ic('next', 18) + '</button>'; }).join('') +
        '<input id="lditem" maxlength="24" autocomplete="off" placeholder="Name, such as Roof fan" value="' + esc(edit.lditem || '') + '">' + row(ldBtn('item', 'Measure it'), ldBtn('next', 'That\'s everything', 'acc')) + row(stop, '')) + doneList;
    } else if (/^hand_/.test(s)) {
      h += ldCard('<h3>' + ic('fan', 20) + esc(T.name || '') + '</h3>' + adds +
        (s === 'hand_run' ? meter + '<p class="mut">' + secs + '. Leave it on.</p>' : s === 'hand_on' ? T.ready ? '<p class="lab">Turn it on</p>' : settle : s === 'hand_back' ? '<p class="lab">Turn it off</p>' : settle) +
        row(ldBtn('skip', 'Skip'), s === 'hand_on' ? go('next', 'It\'s on', !T.ready) : s === 'hand_back' ? go('next', 'It\'s off') : '') + row(stop, ''));
    } else if (s === 'restore') {
      h += ldCard((T.why && own(LDSTOP, T.why) ? '<p>' + LDSTOP[T.why] + '</p>' : '') + '<p class="mut wait">' + (T.waiting && own(LDWAIT, T.waiting) ? LDWAIT[T.waiting] : 'Putting things back as they were.') + '</p>' +
        (T['for'] > 20 ? ldBtn('leave', 'Leave things as they are', 'wide') : ''));
    } else {
      h += ldLeft() + ldCard('<h3>' + ic('check', 20) + 'Finished</h3>' + (T.why && own(LDSTOP, T.why) ? '<p class="mut">' + LDSTOP[T.why] + '</p>' : '') + (ldResults(T) || '<p class="mut">' + (T.why === 'restart' ? 'What you measured is kept.' : 'Nothing was measured.') + '</p>') +
        '<p class="mut">Turn back on anything you turned off by hand.</p>' + ldBtn('close', 'Done', 'wide acc'));
    }
    return h + '</main>';
  }
  function ldForm(k, v) { return '&' + k + '=' + encodeURIComponent(v); }
  function ldTap(n, b) {
    if (n === 'next1') { ldReady = true; window.scrollTo(0, 0); }
    else if (n === 'back') ldReady = false;
    else if (n === 'start') {
      ldStarts();
      ldAct('start', ldForm('val', ldKeys().map(function (k) { return k + '=' + ldChoice(k).c; }).concat('power=' + ldPower, 'wifi=' + ldWifi, ldPump ? 'pump=' + ldPump : []).join(';')));
    }
    else if (n === 'startadd') {
      var add = ldKeys().filter(function (k) { return ldAdd[k] && /[mbp]/.test(ld.loads[k].c); }).concat(ldAdd.h ? 'h' : [], ldAdd.w ? 'w' : [], ldOwn.length ? 'own' : []), mine = ldOwn;
      var picked = ldAdd; ldStarts(); ldOwn = mine; ldAdd = picked; ld.refused = '';
      ldAct('start', ldForm('val', ldKeys().map(function (k) { return k + '=' + ld.loads[k].c; }).concat('power=' + ld.power, 'wifi=' + ld.wifi, ldPump ? 'pump=' + ldPump : [], 'add=' + add.join(',')).join(';')), '', function () { if (ldRunning() && view === 'settings') { location.hash = 'steps'; window.scrollTo(0, 0); } });
    }
    else if (n === 'addown') {
      var ow = ldTyped((edit.ldown || '').trim());
      if (!ow) { say('Give it a name first.'); return; }
      if (ldHeatKey(ow)) ldAdd[ldHeatKey(ow)] = true;
      else if (ldOwn.indexOf(ow) < 0) ldOwn.push(ow);
      edit.ldown = '';
    }
    else if (n === 'pickit') {
      if (ldItem.charAt(0) === '~' && ldHeatKey(ldItem.slice(1))) ldAdd[ldHeatKey(ldItem.slice(1))] = true;
      else if (ldItem.charAt(0) === '~') { if (ldOwn.indexOf(ldItem.slice(1)) < 0) ldOwn.push(ldItem.slice(1)); } else ldAdd[ldItem] = true;
      location.hash = 'settings/measure'; window.scrollTo(0, 0);
    }
    else if (n === 'forgetit') { if (confirm('Forget this figure? Openarc learns it again as you use it.')) ldAct('forget', ldForm('out', ldItem), 'Forgotten.'); }
    else if (n === 'unname') { if (confirm('Remove this name?')) { ldAct('unname', ldForm('text', ldItem.slice(1))); location.hash = 'settings/measure'; } }
    else if (n === 'next') ldAct('next', ldForm('val', (ld.test || {}).step || ''));
    else if (n === 'more5' || n === 'more10') {
      if (!ldRunning()) return;
      ldAdding = { n: n.slice(4), left: ld.test.left, at: Date.now() };
      ldAct('more', ldForm('val', n.slice(4)));
    }
    else if (n === 'skip' && (ld.test || {}).step === 'heater') { ldAsk.done[ld.test.name] = true; ldAct('skip'); }
    else if (n === 'handdone') { ldAsk.hand = true; ldRedraw(); }
    else if (/^heat(er|off)$/.test(n)) {
      var hn = ldHeater(), hb = b.getAttribute('data-h');
      if (!hn || hn.n !== hb || Date.now() - ldAsk.at < 1000) return;
      if (n === 'heater') ldAct('heater', ldForm('text', hb));
      else { ldAsk.done[hb] = true; if (!ldHeater()) { ldAsk.sent = Date.now(); ldAct('next', ldForm('val', 'hand_off')); } ldRedraw(); }
    }
    else if (n === 'addname') { var an = (edit.ldadd || '').trim(); if (an) { ldNames[an] = true; edit.ldadd = ''; } }
    else if (n === 'base') {
      var nw = (edit.ldadd || '').trim();
      if (nw) { ldNames[nw] = true; edit.ldadd = ''; }
      ldAct('base', ldForm('text', Object.keys(ldNames || {}).filter(function (k) { return ldNames[k]; }).join('\n')));
    }
    else if (n === 'item') { var it = ldTyped((edit.lditem || '').trim()); if (it) { edit.lditem = ''; ldAct('item', ldForm('text', it)); } else say('Give it a name first.'); }
    else if (n === 'leave') { if (confirm('Leave things as they are now? Anything still off stays off, including a fridge.')) ldAct('leave'); }
    else if (n === 'close') { ldStarts(); ldPower = ldWifi = ldPump = ''; ldPick = {}; ldAct('close'); location.hash = 'settings/loads'; }
    else if (n === 'auto') { if (confirm('Forget the figure you saved for always on? Openarc works it out by itself.')) ldAct('auto', '', 'Working it out again.'); }
    else if (n === 'clear') { if (confirm('Forget every figure, measured ones too? Your item names and energy totals stay.')) ldAct('forget', ldForm('val', 'all'), 'Learning again.'); }
    else ldAct(n);
    if (b && /^more/.test(n)) [].forEach.call(b.parentNode.children, function (x) { x.disabled = true; });
    // One tap, one step: the button waits for the unit's answer.
    var ae = document.activeElement;
    if (ae && ae.tagName === 'INPUT') ae.blur();   // the page isn't redrawn while a box has the keyboard
    if (b && /^(next|start|startadd|more5|more10|base|item|heater|heatoff|skip|stop|seen)$/.test(n)) b.disabled = true;
  }
  // The Loads page: the load now, split between the switches that are on.
  function loadsView() {
    var ls = loadSplit(true), V = num(/^battery voltage$/i) || 13.2;
    var h = '<header>' + back('home') + '<div class="hd"><h1>Loads</h1></div></header><main class="pg">';
    if (!ls) return h + '<section class="glass card"><p class="mut">Nothing learned yet.</p></section></main>';
    var row = function (icon, name, sub, a, mut, col) {
      return '<div class="lrow' + (mut ? ' mut' : '') + '"' + (col ? ' style="--lc:' + col + '"' : '') + '>' + ic(icon, 20) + '<span>' + esc(name) + (sub ? ' ' + sub : '') + '</span>' +
        '<b>' + a.toFixed(1) + ' A</b><em>' + Math.round(a * V) + ' W</em></div>';
    };
    var bar = '';
    ls.parts.concat([ls.mix]).forEach(function (p) { if (p.a > 0) bar += '<i style="flex:' + p.a.toFixed(2) + ';' + p.s + '"></i>'; });
    h += '<section class="glass card"><h3>' + ic('bolt', 20) + 'Using now</h3><p class="hro"><b class="big">' + ls.total.toFixed(1) + ' A</b>' +
      Math.round(ls.total * V) + ' W</p><span class="lbar">' + bar + '</span>';
    ls.parts.forEach(function (p) { h += row(p.i, p.n, p.f || ldPumpOf(p.k) || /fridge|freezer|pump|compressor/i.test(p.n) ? '<small>varies</small>' : '', p.a, false, p.c); });
    var of = function (always) { return ((ld && ld.items) || []).filter(function (i) { return !!i.always === always; }).map(function (i) { return i.name + (i.a !== undefined ? ' ' + amps(i.a) : ''); }).join(', '); };
    var on = of(true), may = of(false);
    return h + row('list', 'Mixed', tip(['Everything not on a switch.', on && 'Always on: ' + on, may && 'May also be on: ' + may]), ls.mix.a, true, ls.mix.c) + '</section></main>';
  }
  // Settings, Extras: turn the air conditioner control on or off. Zone RV vans with an S3R only.
  function acCard() {
    var en = find(/^air conditioner control$/i, 'switch');
    if (!en || !find(/^air conditioner$/i, 'climate') || curTpl().name.indexOf('Zone RV') !== 0) return '';
    var on = isOn(en);
    return '<section class="glass card">' +
      '<p class="lab">Air conditioner control</p><div class="seg"><button class="' + (on ? 'sel' : '') + '" data-act="acenable" data-n="on"' + (isAdmin() ? '' : ' disabled') + '>Show</button>' +
      '<button class="' + (on ? '' : 'sel') + '" data-act="acenable" data-n="off"' + (isAdmin() ? '' : ' disabled') + '>Hide</button></div>' +
      '<p class="mut">Mount the unit right under the aircon, top edge pointing at it. Infrared has a short range.</p></section>';
  }
  // Settings, Your van, Loads: Step by step, show or hide the split on the home page, and start over.
  function loadsCard() {
    var sl = find(/^show load split$/i, 'switch'), nl = Object.keys(learnedLoads()).length, on = !sl || isOn(sl);
    if (!sl && !nl) return '';
    var all = allSwitches().filter(function (x) { return x.shown && slotOf(x.cfg); }).length, run = ldRunning(), begun = ldBegun(), got = ld ? ldGot() : 0, todo = ld ? ldTodo() : 0;
    var h = ldLeft() + ldCard('<h3>' + ic('list', 20) + 'Step by step<span class="ltag">Beta</span></h3>' +
      (!ld ? '<p class="mut wait">Loading...</p>' : run || ld.test ? '<p class="lab">' + (run ? 'Running now' : 'Finished') + '</p><button class="b wide acc" data-act="ldgo">' + (run ? 'Show progress' : 'See the results') + '</button>' :
        begun ? '<p class="lab">' + (todo ? got + ' measured, ' + todo + ' to go' : got + ' measured') + '</p><button class="b wide acc" data-act="view" data-n="settings/measure">Add or measure more</button><button class="b wide" data-act="ldgo">Do it all again</button>' :
          '<p class="mut">Measures what each thing draws. Allow 30 minutes.</p><button class="b wide acc" data-act="ldgo">Start</button>'));
    if (ld && !begun && !run) h += rows('', navRow('view', 'quick', 'bolt', 'Learned so far', { t: nl + ' of ' + Math.max(nl, all) + ' switches' }));
    if (sl) h += ldCard('<p class="lab">On the home page</p><div class="seg"><button class="' + (on ? 'sel' : '') + '" data-act="loadsshow" data-n="on">Show</button>' +
      '<button class="' + (on ? '' : 'sel') + '" data-act="loadsshow" data-n="off">Hide</button></div>');
    if ((nl || begun) && ld && !run) h += rows('', navRow('view', 'settings/startover', 'refresh', 'Start over', { t: 'Forget learned or measured figures' }));
    return h;
  }
  /* --------------------------------------------------------------- level */
  // The level sensor (SavvyLevel), from /auth/level. It shows how the van
  // sits now, never what to do about it, as a lean can be on purpose. The unit reads the sensor only while it's asked with open=1, so that is sent only while a reading is on screen.
  var lv = null, lvAt = 0, lvBusy = false, lvTab = 'level', lvNew = true, lvFail = 0, lvSeen = 0, lvSeq = 0, lvOld = false, lvMore = false, lvSince = 0;
  function levelSet() { return txt(/^level sensor$/i) === 'Set up'; }
  function lvShowing() { return view === 'level' || view === 'settings' && spage === 'level' && !!lv && (lv.trial || /^(finding|nothing)$/.test(lv.state)); }
  function lvGot(j) { lv = j; lvFail = 0; lvSeen = Date.now(); lvSeq++; schedule(); }
  function lvFresh() { return Date.now() - lvSeen < 5000; }   // an older figure is never shown as if it were now
  function loadLevel() {
    if (lvBusy) return;
    lvBusy = true; lvAt = Date.now();
    var w = lvNew && view === 'level', seq = lvSeq, stop = window.AbortController ? new AbortController() : null;
    var late = setTimeout(function () { if (stop) stop.abort(); }, 4000);
    fetch('/auth/level' + (lvShowing() ? '?open=1' + (w ? '&wake=1' : '') : ''), { cache: 'no-store', credentials: 'same-origin', signal: stop ? stop.signal : undefined })
      .then(function (r) { if (!r.ok) throw new Error(); return r.json(); })
      .then(function (j) { clearTimeout(late); lvBusy = false; lvAt = Date.now(); if (w) lvNew = false; if (seq === lvSeq) lvGot(j); },   // not one from before a tap
        function () { clearTimeout(late); lvBusy = false; lvAt = Date.now(); if (++lvFail === 4) { lv = null; schedule(); } });
  }
  setInterval(function () {
    var on = view === 'level' || view === 'settings' && spage === 'level' && isAdmin();
    if (view !== 'level') { lvNew = true; lvMore = false; lvTurned = {}; lvSince = 0; }
    if (!on || document.hidden) return;
    if (lvShowing() && lvOld === lvFresh()) { lvOld = !lvOld; schedule(); }
    if (Date.now() - lvAt >= (lvShowing() ? 500 : 5000)) loadLevel();
  }, 250);
  function lvAct(act, val, done) {
    lvSeq++;
    return authPost('/auth/level', 'do=' + act + (val === undefined ? '' : '&val=' + encodeURIComponent(val))).then(function (j) { lvGot(j); lvAt = 0; if (done) say(done); },
      function (e) { say(e.message); ldRedraw(); if (e.status === 401 || e.status === 403) loadAuth(); });
  }
  function levelTile() {
    return levelSet() ? '<button class="glass tile actile lvtile" data-act="view" data-n="level"><span class="bub">' + ic('level', 22) + '</span><span class="nm">Level</span>' + ic('next', 20) + '</button>' : '';
  }
  // The van and a motorhome, square on from behind and from the left, 250 points to the metre with the ground at
  // 925. One path for each colour: body, chassis, tyres, glass, steel, rims, stripe, seams, red, lamps.
  var LVP = {
    rear: ['M1064 782 c0 -2 -12 -2 -99 -2 l-98 0 -4 -3 c-2 -2 -4 -4 -5 -6 -2 -2 -3 -3 -4 -3 -2 0 -2 -7 -1 -9 3 -1 3 -6 1 -6 -2 1 -2 -2 -2 -19 0 -19 0 -20 -2 -20 -1 0 -2 -1 -2 -1 0 -1 1 -2 2 -2 1 0 1 -2 1 -9 0 -7 0 -9 -1 -9 -2 0 -2 -5 -2 -38 0 -37 0 -38 2 -38 2 0 2 -1 2 -88 0 -78 0 -89 -1 -89 -2 0 -2 -3 -2 -22 0 -12 0 -23 -1 -25 0 -3 0 -3 1 -3 2 1 2 -1 2 -17 0 -16 0 -18 -2 -18 -1 0 -1 -1 -1 -2 1 -1 1 -7 1 -13 0 -8 0 -10 2 -10 1 0 1 -3 1 -18 0 -10 0 -19 1 -21 l0 -4 51 0 51 0 0 3 c0 3 -1 5 -3 8 -36 49 -17 120 39 147 92 46 187 -64 127 -147 -2 -3 -3 -5 -3 -8 l0 -3 35 0 35 0 0 3 c0 3 -1 5 -3 8 -60 83 35 193 127 147 56 -27 75 -98 39 -147 -2 -3 -3 -5 -3 -8 l0 -3 51 0 51 0 0 4 c2 9 1 64 0 64 -2 0 -2 8 -2 63 0 56 0 63 2 62 1 0 1 8 1 70 0 62 0 70 -1 70 -3 -1 -3 138 0 139 1 2 1 9 -1 9 -1 0 -2 1 -3 3 -2 2 -4 4 -6 6 l-3 3 -102 0 c-89 0 -102 0 -100 2 2 1 -9 1 -83 1 -74 0 -85 0 -85 -1z m-151 -42 c0 -2 -1 -3 -8 -3 -7 0 -9 1 -8 5 2 3 16 1 16 -2z m268 2 c3 -5 1 -5 -31 -5 -25 0 -30 0 -31 2 -3 4 -1 4 31 4 25 0 30 0 31 -1z m222 -2 c0 -2 -1 -3 -8 -3 -7 0 -9 1 -8 5 2 3 16 1 16 -2z m-109 -93 c9 -4 9 -4 13 -13 l3 -8 0 -38 0 -38 -3 -8 c-4 -10 -4 -10 -13 -14 l-8 -3 -136 0 -135 0 -8 3 c-10 4 -10 4 -14 14 l-3 8 0 38 0 38 3 8 c4 9 3 9 13 13 l8 3 136 0 136 0 8 -3z m-390 -193 c2 -1 3 -2 3 -3 1 -3 1 -139 0 -142 -1 -6 -23 -6 -24 0 -1 3 -1 139 0 142 1 4 13 6 21 3z m510 0 c2 -1 3 -2 3 -3 1 -3 1 -139 0 -142 -1 -6 -23 -6 -24 0 -1 3 -1 139 0 142 1 4 13 6 21 3z M848 277 c0 -1 1 -2 2 -2 1 0 1 -1 1 -6 0 -7 1 -10 3 -10 1 0 1 2 1 10 l0 9 -3 0 c-3 0 -4 0 -4 -1z', 'M853 353 c0 -3 0 -5 1 -5 1 0 1 2 1 5 0 3 0 5 -1 5 -1 0 -1 -2 -1 -5z M845 352 l-3 -3 0 -34 0 -34 3 -3 c1 -2 3 -3 5 -3 l2 0 0 -33 c0 -30 0 -34 -1 -34 -2 0 -2 -2 -2 -8 0 -14 -2 -13 35 -13 l31 0 0 7 0 6 235 0 235 0 0 -6 0 -7 31 0 31 0 2 2 c3 3 3 19 1 19 -2 0 -2 4 -2 34 l0 33 2 0 c1 0 4 1 5 3 l3 2 0 35 0 35 -3 2 c-2 2 -4 3 -6 3 l-4 0 0 -29 c0 -16 0 -30 -1 -32 l0 -4 -48 0 c-42 0 -48 0 -47 2 1 4 -5 1 -10 -5 -12 -13 -32 -26 -41 -26 -3 0 -4 0 -4 -1 0 -2 -2 -3 -4 -3 -1 0 -1 1 -1 2 0 2 -1 2 -6 2 l-7 0 0 -3 c0 -3 0 -4 -2 -4 -1 0 -2 1 -2 3 0 2 0 2 -7 2 -7 0 -7 0 -7 -2 0 -2 -1 -3 -2 -3 -2 0 -2 1 -2 4 l0 3 -6 0 c-6 0 -7 0 -7 -2 0 -1 0 -2 -1 -2 -2 0 -4 1 -4 3 0 1 -1 1 -4 1 -9 0 -29 13 -41 26 -5 6 -11 9 -10 5 1 -2 -3 -2 -31 -2 -28 0 -32 0 -31 2 1 4 -5 1 -10 -5 -12 -13 -32 -26 -41 -26 -3 0 -4 0 -4 -1 0 -2 -2 -3 -4 -3 -1 0 -1 1 -1 2 0 2 -1 2 -6 2 l-7 0 0 -3 c0 -3 0 -4 -2 -4 -1 0 -2 1 -2 3 0 2 0 2 -7 2 -7 0 -7 0 -7 -2 0 -2 -1 -3 -2 -3 -2 0 -2 1 -2 4 l0 3 -6 0 c-6 0 -7 0 -7 -2 0 -1 0 -2 -1 -2 -2 0 -4 1 -4 3 0 1 -1 1 -4 1 -9 0 -29 13 -41 26 -5 6 -11 9 -10 5 1 -2 -5 -2 -47 -2 l-48 0 0 4 c-1 2 -1 5 -1 7 0 1 -1 3 -1 3 -1 1 -1 1 0 2 1 0 2 41 0 41 0 0 -1 -3 -1 -7 -1 -6 -1 -5 -1 4 0 12 -2 14 -7 8z m350 -110 l0 -14 -45 0 -45 0 0 14 0 13 45 0 45 0 0 -13z', 'M1059 788 c0 -1 1 -2 2 -2 0 0 2 -1 2 -3 1 -3 2 -3 6 -3 5 0 6 3 1 5 -1 0 -2 2 -3 2 0 3 -8 3 -8 1z M817 753 c-2 -2 -3 -14 -2 -28 1 -14 0 -14 21 -14 14 0 17 0 17 -1 0 -1 0 -2 1 -2 2 0 1 45 -1 45 -3 2 -34 1 -36 0z M853 658 c0 -24 0 -38 -1 -38 -1 0 -1 13 -1 37 0 29 0 36 -1 36 -2 0 -5 -3 -5 -6 0 -2 -1 -3 -1 -4 -2 -2 -3 -76 -1 -76 1 0 1 -8 1 -23 0 -15 0 -23 -1 -23 -1 0 -1 -1 -1 -1 0 -1 0 -2 -1 -2 -1 0 -1 -1 -1 -1 0 -1 0 -2 1 -2 1 0 1 -1 1 -1 0 -1 0 -2 1 -2 3 -1 2 -49 -1 -49 -2 0 -2 -1 -2 -4 0 -4 0 -5 2 -5 2 0 2 -1 2 -7 0 -8 2 -10 7 -10 l4 0 0 68 c0 38 -1 87 -1 110 l-1 42 0 -39z M1003 650 c-10 -4 -9 -4 -13 -13 l-3 -8 0 -41 0 -41 3 -8 c4 -10 4 -10 14 -14 l8 -3 138 0 139 0 8 3 c9 4 9 4 13 14 l3 8 0 41 0 41 -3 8 c-4 9 -4 9 -13 13 l-8 3 -139 0 -139 0 -8 -3z m287 -11 c5 -2 6 -4 8 -8 l3 -4 0 -39 0 -39 -3 -5 c-2 -4 -3 -6 -8 -8 l-5 -2 -135 0 -134 0 -6 2 c-5 2 -6 4 -8 8 l-2 5 0 39 0 39 2 4 c2 4 3 6 8 8 l6 2 134 0 135 0 5 -2z M1066 542 l0 -5 84 0 84 0 0 5 0 4 -84 0 -84 0 0 -4z M1445 619 c-1 -5 1 -138 2 -139 3 0 6 3 6 6 0 2 0 3 1 4 1 0 1 2 1 4 0 2 0 3 2 3 0 0 1 1 1 2 0 0 -1 1 -1 1 -2 0 -2 7 -2 55 0 35 0 55 -1 56 -1 0 -1 1 -1 3 0 4 -6 8 -8 5z M1018 459 c-77 -13 -114 -104 -67 -167 13 -17 37 -34 48 -34 3 0 4 0 4 -1 0 -1 2 -2 5 -3 5 -2 6 -1 6 2 0 2 1 2 4 2 3 0 3 0 3 -3 0 -3 0 -4 4 -4 6 -1 6 -1 6 2 0 2 0 3 4 3 4 0 4 -1 4 -3 0 -3 0 -3 4 -3 2 1 4 1 5 1 1 0 1 1 1 4 0 3 0 3 4 3 2 0 3 0 3 -2 0 -3 1 -4 6 -2 3 1 5 2 5 3 0 1 1 1 4 1 16 0 45 25 57 50 39 77 -25 164 -110 151z m27 -50 c9 -2 11 -2 17 -7 10 -7 10 -7 0 -3 -2 1 -5 2 -7 2 l-3 0 -5 -16 c-6 -25 -7 -24 18 -18 l16 4 0 4 c0 2 -1 5 -2 7 -2 6 -3 9 -2 8 43 -49 -28 -120 -76 -77 -2 1 1 0 7 -2 2 -1 5 -2 7 -2 l4 0 4 16 c6 25 7 24 -18 18 l-16 -4 0 -4 c0 -3 0 -4 4 -11 0 -3 1 -4 0 -3 -30 32 -7 84 41 90 1 0 5 -1 11 -2z M1017 403 c-17 -7 -17 -7 -1 -23 11 -11 12 -12 15 -12 l3 1 5 16 c7 27 5 29 -22 18z M987 372 c-11 -26 -9 -28 19 -21 l16 5 0 3 c0 6 -20 27 -26 27 l-4 0 -5 -14z M1064 359 l-15 -5 -1 -3 c0 -6 20 -27 26 -27 l4 0 5 14 c11 26 9 28 -19 21z M1035 341 c-6 -17 -9 -37 -6 -39 6 -3 37 8 37 13 0 8 -28 32 -31 26z M1248 459 c-77 -13 -114 -104 -67 -167 13 -17 37 -34 48 -34 3 0 4 0 4 -1 0 -1 2 -2 5 -3 5 -2 6 -1 6 2 0 2 1 2 4 2 3 0 3 0 3 -3 0 -3 0 -4 4 -4 6 -1 6 -1 6 2 0 2 0 3 4 3 4 0 4 -1 4 -3 0 -3 0 -3 4 -3 2 1 4 1 5 1 1 0 1 1 1 4 0 3 0 3 4 3 2 0 3 0 3 -2 0 -3 1 -4 6 -2 3 1 5 2 5 3 0 1 1 1 4 1 16 0 45 25 57 50 39 77 -25 164 -110 151z m27 -50 c9 -2 11 -2 17 -7 10 -7 10 -7 0 -3 -2 1 -5 2 -7 2 l-3 0 -5 -16 c-6 -25 -7 -24 18 -18 l16 4 0 4 c0 2 -1 5 -2 7 -2 6 -3 9 -2 8 43 -49 -28 -120 -76 -77 -2 1 1 0 7 -2 2 -1 5 -2 7 -2 l4 0 4 16 c6 25 7 24 -18 18 l-16 -4 0 -4 c0 -3 0 -4 4 -11 0 -3 1 -4 0 -3 -30 32 -7 84 41 90 1 0 5 -1 11 -2z M1247 403 c-17 -7 -17 -7 -1 -23 11 -11 12 -12 15 -12 l3 1 5 16 c7 27 5 29 -22 18z M1217 372 c-11 -26 -9 -28 19 -21 l16 5 0 3 c0 6 -20 27 -26 27 l-4 0 -5 -14z M1294 359 l-15 -5 -1 -3 c0 -6 20 -27 26 -27 l4 0 5 14 c11 26 9 28 -19 21z M1265 341 c-6 -17 -9 -37 -6 -39 6 -3 37 8 37 13 0 8 -28 32 -31 26z M883 457 c-2 -1 -3 -2 -3 -3 -1 -3 -1 -145 0 -148 1 -6 29 -6 30 0 1 3 1 145 0 148 -1 4 -19 6 -27 3z m16 -17 c3 -2 3 -55 0 -56 -3 -1 -7 -1 -8 1 -3 2 -3 54 0 56 2 1 7 1 8 -1z m0 -75 c5 -4 2 -17 -4 -17 -6 0 -9 15 -4 18 2 1 7 1 8 -1z m1 -36 c3 -5 -1 -11 -7 -9 -5 1 -5 9 -1 10 2 1 7 0 8 -1z M1393 457 c-2 -1 -3 -2 -3 -3 -1 -3 -1 -145 0 -148 1 -6 29 -6 30 0 1 3 1 145 0 148 -1 4 -19 6 -27 3z m16 -17 c3 -2 3 -55 0 -56 -3 -1 -7 -1 -8 1 -3 2 -3 54 0 56 2 1 7 1 8 -1z m0 -75 c5 -4 2 -17 -4 -17 -6 0 -9 15 -4 18 2 1 7 1 8 -1z m1 -36 c3 -5 -1 -11 -7 -9 -5 1 -5 9 -1 10 2 1 7 0 8 -1z M853 348 c0 -4 0 -7 1 -7 1 0 1 3 1 7 0 3 0 6 -1 6 -1 0 -1 -3 -1 -6z M849 348 c0 -3 0 -4 2 -4 1 0 1 1 1 4 0 2 0 3 -1 3 -2 0 -2 -1 -2 -3z M1012 224 c0 -2 2 -2 13 -2 11 0 13 0 13 2 0 1 -2 1 -13 1 -11 0 -13 0 -13 -1z M1262 224 c0 -2 2 -2 13 -2 11 0 13 0 13 2 0 1 -2 1 -13 1 -11 0 -13 0 -13 -1z M847 195 l0 -14 -10 0 -10 0 0 -6 0 -6 10 0 10 0 0 -26 0 -26 3 0 c1 0 2 -1 2 -1 0 -1 1 -2 2 -2 1 0 2 0 2 -1 0 -1 -1 -1 -2 -1 -2 0 -2 -1 -2 -31 l0 -32 17 0 16 0 0 3 c0 3 0 3 5 3 5 0 5 0 5 -3 l0 -3 17 0 16 0 0 34 0 34 70 0 c61 0 69 0 69 -1 0 -1 1 -2 2 -2 1 0 2 1 2 2 0 1 1 1 5 1 4 0 4 0 2 -1 -6 -3 -9 -41 -4 -54 3 -9 14 -9 17 0 5 13 2 51 -4 54 -2 1 -2 1 2 1 4 0 5 0 5 -1 0 -1 1 -2 2 -2 1 0 2 1 2 2 0 1 16 1 137 1 121 0 137 0 137 -1 0 -1 1 -2 2 -2 1 0 2 0 2 -1 0 -1 -1 -1 -2 -1 -2 0 -2 -1 -2 -31 l0 -32 17 0 16 0 0 3 c0 3 0 3 5 3 5 0 5 0 5 -3 l0 -3 17 0 16 0 0 34 0 34 3 0 2 0 0 46 0 45 -2 0 c-3 0 -3 0 -3 -7 0 -11 1 -11 -32 -11 l-28 0 0 7 0 6 -238 0 -238 0 0 -6 0 -7 -28 0 c-33 0 -32 0 -32 11 0 7 0 7 -2 7 l-3 0 0 -13z m227 -19 c0 -2 2 -2 9 -2 6 0 8 0 8 2 0 1 16 1 138 1 l138 0 0 -17 0 -17 -138 0 c-122 0 -138 0 -138 2 0 1 -2 1 -8 1 -7 0 -9 0 -9 -1 0 -2 -8 -2 -70 -2 l-71 0 0 17 0 17 71 0 c62 0 70 0 70 -1z M1070 111 c-1 -2 -1 -26 0 -26 1 0 1 5 1 14 0 14 0 16 -1 12z M1094 99 c0 -9 0 -14 1 -14 1 0 1 25 0 27 -1 1 -1 -3 -1 -13z', 'M1060 796 c0 -2 -7 -2 -55 -2 l-55 0 0 -4 0 -4 57 0 c50 0 57 0 57 -1 1 -2 11 -2 86 -2 75 0 85 0 86 2 0 1 7 1 57 1 l57 0 0 4 0 4 -55 0 c-48 0 -55 0 -55 2 0 1 -11 1 -90 1 -79 0 -90 0 -90 -1z M843 683 c-2 -2 -2 -134 1 -136 1 -1 1 -4 1 -14 0 -11 0 -13 -1 -13 -2 0 -2 -2 -2 -10 0 -8 0 -10 2 -10 0 0 1 -1 1 -1 0 -1 -1 -2 -2 -2 -2 0 -1 -10 2 -11 l2 0 0 62 c0 41 0 63 -1 63 -1 -1 -1 12 -1 36 0 30 -1 37 -2 36z M1007 642 c-5 -2 -6 -4 -8 -8 l-2 -4 0 -42 0 -42 2 -5 c2 -4 3 -6 8 -8 l6 -2 137 0 138 0 5 2 c5 2 6 4 8 8 l3 5 0 42 0 42 -3 4 c-2 4 -3 6 -8 8 l-5 2 -138 0 -137 0 -6 -2z m224 -100 c0 -2 -10 -2 -81 -2 -71 0 -81 0 -81 2 0 1 10 1 81 1 71 0 81 0 81 -1z M1453 550 c0 -40 0 -61 1 -60 1 0 1 21 1 60 0 39 0 60 -1 61 -1 0 -1 -21 -1 -61z', 'M841 519 c-2 -2 -2 -126 0 -128 2 -1 8 -1 10 0 1 0 1 7 1 24 l1 23 0 -25 c0 -16 0 -25 1 -25 1 0 1 16 1 46 0 47 0 47 -2 46 -3 0 -6 3 -6 6 0 2 0 3 -1 4 -1 0 -1 2 -1 4 0 2 0 3 -1 3 -1 0 -2 1 -2 2 0 0 1 1 2 1 1 0 1 2 1 10 0 10 -1 12 -4 9z M1021 412 c-21 -4 -39 -23 -43 -46 l-2 -11 2 -11 c4 -24 22 -42 46 -46 l11 -2 11 2 c24 4 42 22 46 46 l2 11 -2 11 c-6 33 -36 53 -71 46z m17 -7 c1 -1 2 -2 2 -3 -1 -1 0 -2 6 -5 8 -3 8 -3 8 -1 0 10 19 -6 24 -20 0 -2 0 -2 -2 -2 -2 0 -2 0 1 -8 3 -6 4 -7 5 -6 5 1 5 -4 -2 -19 -5 -14 -6 -15 -8 -13 0 1 -1 0 -2 -3 -2 -3 -3 -4 -6 -5 -4 -1 -4 -1 -2 -3 2 -3 -26 -14 -30 -12 -1 1 -2 2 -2 3 1 1 0 2 -6 5 -8 3 -8 3 -8 1 0 -10 -19 6 -24 20 0 2 0 2 2 2 2 0 2 0 -1 8 -3 6 -4 7 -5 6 -5 -1 -5 4 2 19 5 14 6 15 8 13 0 -1 1 0 2 3 2 3 3 4 6 5 4 1 4 1 2 3 -2 3 26 14 30 12z M1026 364 c-2 -2 -2 -3 -2 -9 0 -6 0 -7 2 -9 7 -7 20 -2 20 9 0 10 -1 11 -11 11 -6 0 -7 0 -9 -2z M1251 412 c-21 -4 -39 -23 -43 -46 l-2 -11 2 -11 c4 -24 22 -42 46 -46 l11 -2 11 2 c24 4 42 22 46 46 l2 11 -2 11 c-6 33 -36 53 -71 46z m17 -7 c1 -1 2 -2 2 -3 -1 -1 0 -2 6 -5 8 -3 8 -3 8 -1 0 10 19 -6 24 -20 0 -2 0 -2 -2 -2 -2 0 -2 0 1 -8 3 -6 4 -7 5 -6 5 1 5 -4 -2 -19 -5 -14 -6 -15 -8 -13 0 1 -1 0 -2 -3 -2 -3 -3 -4 -6 -5 -4 -1 -4 -1 -2 -3 2 -3 -26 -14 -30 -12 -1 1 -2 2 -2 3 1 1 0 2 -6 5 -8 3 -8 3 -8 1 0 -10 -19 6 -24 20 0 2 0 2 2 2 2 0 2 0 -1 8 -3 6 -4 7 -5 6 -5 -1 -5 4 2 19 5 14 6 15 8 13 0 -1 1 0 2 3 2 3 3 4 6 5 4 1 4 1 2 3 -2 3 26 14 30 12z M1256 364 c-2 -2 -2 -3 -2 -9 0 -6 0 -7 2 -9 7 -7 20 -2 20 9 0 10 -1 11 -11 11 -6 0 -7 0 -9 -2z M1074 160 l0 -17 9 0 8 0 0 17 0 17 -8 0 -9 0 0 -17z M1067 101 c0 -15 0 -16 2 -16 2 0 2 1 2 16 0 15 0 16 -2 16 -2 0 -2 -1 -2 -16z M1094 101 c0 -15 0 -16 2 -16 2 0 2 1 2 16 0 15 0 16 -2 16 -2 0 -2 -1 -2 -16z', 'M1039 400 c-5 -18 -7 -27 -8 -28 0 -1 -4 2 -12 11 l-12 11 -4 -1 c-3 -1 -5 -2 -6 -5 l-1 -4 12 -12 c7 -7 11 -12 10 -13 0 0 -7 -3 -16 -5 -18 -5 -17 -3 -13 -11 3 -8 2 -8 18 -4 7 2 13 4 15 4 2 1 2 1 -3 -16 -4 -16 -4 -15 4 -18 8 -4 6 -5 11 13 2 8 4 15 5 16 0 1 4 -2 12 -11 l12 -11 4 1 c3 1 5 2 6 5 l1 4 -12 12 c-7 7 -11 12 -10 13 0 0 7 3 16 5 18 5 17 3 13 11 -3 8 -2 8 -18 4 -7 -2 -13 -4 -14 -4 -3 -1 -3 -1 2 16 4 16 4 15 -3 18 -4 1 -7 3 -7 3 -1 0 -1 -2 -2 -4z m2 -39 c5 -5 1 -14 -6 -14 -5 0 -8 3 -8 8 0 5 3 8 8 8 3 0 5 -1 6 -2z M1269 400 c-5 -18 -7 -27 -8 -28 0 -1 -4 2 -12 11 l-12 11 -4 -1 c-3 -1 -5 -2 -6 -5 l-1 -4 12 -12 c7 -7 11 -12 10 -13 0 0 -7 -3 -16 -5 -18 -5 -17 -3 -13 -11 3 -8 2 -8 18 -4 7 2 13 4 15 4 2 1 2 1 -3 -16 -4 -16 -4 -15 4 -18 8 -4 6 -5 11 13 2 8 4 15 5 16 0 1 4 -2 12 -11 l12 -11 4 1 c3 1 5 2 6 5 l1 4 -12 12 c-7 7 -11 12 -10 13 0 0 7 3 16 5 18 5 17 3 13 11 -3 8 -2 8 -18 4 -7 -2 -13 -4 -14 -4 -3 -1 -3 -1 2 16 4 16 4 15 -3 18 -4 1 -7 3 -7 3 -1 0 -1 -2 -2 -4z m2 -39 c5 -5 1 -14 -6 -14 -5 0 -8 3 -8 8 0 5 3 8 8 8 3 0 5 -1 6 -2z', 'M853 414 c0 -5 1 -7 2 -3 1 3 0 8 -1 8 -1 0 -1 -2 -1 -5z', 'M1071 825 c-8 -4 -11 -10 -11 -23 l0 -8 90 0 90 0 0 8 c0 13 -3 19 -11 23 l-6 3 -73 0 -72 0 -7 -3z M1064 785 c0 -6 160 -8 169 -3 6 4 6 4 -83 4 -57 0 -86 0 -86 -1z M851 767 c-2 -2 -1 -6 1 -7 1 -1 2 -1 3 -1 1 1 2 8 1 8 -1 1 -4 1 -5 0z M1444 767 c-1 0 0 -7 1 -8 1 -1 5 2 5 4 0 4 -4 7 -6 4z M853 666 c0 -29 0 -46 1 -46 1 -1 1 15 1 45 0 31 0 47 -1 47 -1 0 -1 -16 -1 -46z M854 480 c-1 -1 -1 -64 0 -64 1 0 1 12 1 33 0 17 0 32 0 32 -1 0 -1 0 -1 -1z M853 372 c0 -26 0 -41 1 -41 1 -1 1 13 1 40 0 27 0 41 -1 41 -1 0 -1 -14 -1 -40z M889 333 c-2 -1 -3 -2 -3 -8 0 -8 1 -8 9 -8 8 0 9 0 9 8 0 8 -7 12 -15 8z M1399 333 c-2 -1 -3 -2 -3 -8 0 -8 1 -8 9 -8 8 0 9 0 9 8 0 8 -7 12 -15 8z M1102 242 l0 -17 48 0 48 0 0 17 0 16 -48 0 -48 0 0 -16z', 'M894 745 c0 -1 0 -4 0 -6 l1 -4 10 0 11 0 0 5 0 6 -11 0 c-8 0 -10 0 -11 -1z M1116 745 c0 -1 -1 -3 -1 -5 0 -6 -1 -6 35 -6 36 0 35 0 35 6 0 6 1 6 -35 6 -24 0 -33 0 -34 -1z M1384 745 c0 -1 0 -4 0 -6 l1 -4 10 0 11 0 0 5 0 6 -11 0 c-8 0 -10 0 -11 -1z M888 444 c-3 -2 -3 -60 0 -62 1 -2 11 -3 14 -1 3 1 3 60 0 62 -1 2 -11 3 -14 1z M1398 444 c-3 -2 -3 -60 0 -62 1 -2 11 -3 14 -1 3 1 3 60 0 62 -1 2 -11 3 -14 1z M851 309 c-3 -1 -3 -7 0 -8 3 -1 4 0 4 4 0 4 -2 5 -4 4z', 'M888 369 c-3 -2 -3 -20 0 -22 1 -2 11 -3 14 -1 3 1 3 20 0 22 -1 2 -11 3 -14 1z M1398 369 c-3 -2 -3 -20 0 -22 1 -2 11 -3 14 -1 3 1 3 20 0 22 -1 2 -11 3 -14 1z'],
    side: ['M989 782 c0 -2 -22 -2 -188 -2 l-187 0 -8 -2 c-15 -4 -11 3 -76 -134 -68 -142 -60 -112 -60 -205 l0 -75 5 -12 4 -11 29 -27 c16 -14 29 -27 29 -28 0 -1 1 -1 3 0 2 0 68 1 147 1 l143 0 0 -4 c0 -10 5 -18 12 -22 l7 -3 77 0 77 1 5 3 c7 3 12 12 12 21 l0 4 33 0 33 0 25 31 c13 17 26 32 27 33 4 2 470 2 474 0 1 -1 14 -16 28 -33 l25 -31 150 0 c146 0 150 0 149 2 -3 3 2 15 6 14 1 0 2 0 2 2 2 6 1 152 0 152 -2 0 -2 4 -2 34 0 29 0 33 2 32 1 -1 1 6 1 64 0 59 0 66 -1 65 -2 -1 -2 3 -2 34 l0 36 -5 11 -5 11 -16 14 c-15 14 -16 15 -26 18 l-10 4 -172 0 c-149 0 -171 0 -169 2 2 1 -13 1 -117 1 -104 0 -119 0 -117 -1 2 -2 -12 -2 -110 -2 -99 0 -112 0 -112 2 0 1 -7 1 -61 1 -54 0 -61 0 -61 -1z m924 -18 c2 -2 -1305 -3 -1310 -1 -1 0 -2 1 -1 1 0 1 1311 1 1311 0z m-1171 -15 c0 -1 1 -3 1 -6 0 -5 5 -6 8 -1 1 1 4 3 6 4 7 3 1104 3 1111 0 2 -1 5 -3 6 -4 3 -5 8 -4 8 1 0 5 2 8 5 6 2 -2 2 -31 0 -33 -3 -2 -5 1 -5 6 0 5 -5 6 -8 1 -1 -1 -4 -3 -6 -4 -7 -3 -1104 -3 -1111 0 -2 1 -5 3 -6 4 -3 5 -8 4 -8 -1 0 -5 -2 -8 -4 -6 -4 3 -2 34 1 34 0 0 1 -1 2 -1z m222 -62 c9 -4 9 -4 13 -13 l3 -8 0 -51 0 -50 -3 -8 c-4 -10 -4 -10 -13 -14 l-8 -3 -31 0 -30 0 -8 3 c-10 4 -10 4 -14 14 l-3 8 0 50 0 51 3 8 c4 9 3 9 13 13 l8 3 31 0 31 0 8 -3z m-153 -5 c3 -4 0 -5 -13 -5 -10 0 -13 0 -14 2 -3 3 0 4 14 4 9 0 12 0 13 -1z m-41 -68 l8 -3 3 -9 4 -9 0 -43 0 -43 -4 -9 -3 -9 -8 -3 -8 -3 -85 0 -84 0 -8 3 -8 3 -3 9 -4 9 0 43 0 43 4 9 3 9 8 3 8 3 84 0 85 0 8 -3z m650 0 l8 -3 3 -9 4 -9 0 -43 0 -43 -4 -9 -3 -9 -8 -3 -8 -3 -97 0 -97 0 -8 3 -8 3 -3 9 -4 9 0 43 0 43 4 9 3 9 8 3 8 3 97 0 97 0 8 -3z m413 0 l8 -3 3 -8 3 -9 0 -44 0 -44 -3 -9 -3 -8 -8 -3 -9 -3 -111 0 -112 0 -9 3 -8 3 -3 8 -3 9 0 44 0 44 3 9 3 8 8 3 8 3 112 0 112 0 9 -3z m-792 -159 c0 -39 0 -60 -1 -60 -1 0 -1 21 -1 60 0 39 0 60 1 60 1 0 1 -21 1 -60z m-43 5 l0 -17 -3 0 -2 0 -1 16 c0 18 0 19 3 19 2 0 3 -1 3 -18z m-363 -20 c64 -3 115 -6 114 -6 -3 0 -244 4 -245 4 0 0 0 2 0 4 l-1 3 8 0 c5 0 60 -3 124 -5z m-79 -134 c2 -2 -1 -3 -6 -3 -2 0 -5 0 -6 1 -2 2 1 3 6 3 2 0 5 0 6 -1z m245 0 c2 -2 -1 -3 -6 -3 -2 0 -5 0 -6 1 -2 2 1 3 6 3 2 0 5 0 6 -1z m1143 0 c2 -2 -1 -3 -6 -3 -3 0 -6 0 -7 1 -2 2 1 3 7 3 2 0 5 0 6 -1z M1151 326 c-7 -5 -39 -42 -39 -46 l0 -3 57 0 56 0 0 3 c0 4 5 5 5 1 1 -3 1 -3 8 -3 l7 0 0 5 c0 4 0 4 3 4 1 0 2 -1 2 -2 0 -5 1 -6 8 -6 6 0 7 1 7 6 0 1 1 2 3 2 2 0 2 0 2 -4 l0 -5 7 0 c7 0 7 0 8 3 0 4 5 3 5 -1 l0 -3 85 0 85 0 0 3 c0 4 5 5 5 1 1 -3 1 -3 8 -3 l7 0 0 5 c0 4 0 4 3 4 1 0 2 -1 2 -2 0 -5 1 -6 8 -6 6 0 7 1 7 6 0 1 1 2 3 2 2 0 2 0 2 -4 l0 -5 7 0 c7 0 7 0 8 3 0 4 5 3 5 -1 l0 -3 57 0 56 0 0 3 c0 4 -35 44 -40 47 -2 1 -54 1 -223 1 l-221 0 -3 -2z', 'M1135 354 c-1 -1 -14 -16 -27 -33 l-25 -31 -32 0 c-27 0 -31 0 -31 2 0 0 -1 1 -1 1 -2 0 -2 -1 -2 -5 0 -12 -4 -20 -12 -23 l-5 -3 -74 -1 -74 0 -7 3 c-8 4 -12 12 -12 23 0 5 0 6 -1 6 -1 0 -2 -1 -2 -1 0 -2 -17 -2 -144 -2 -161 0 -149 1 -149 -8 l0 -5 23 -24 c13 -14 26 -27 29 -31 l6 -6 -176 0 c-156 0 -176 0 -176 2 0 1 -2 1 -13 1 -11 0 -13 0 -13 -1 0 -2 -6 -2 -47 -2 -31 0 -48 0 -48 -1 0 -2 -25 -1 -26 1 -4 4 -11 -2 -11 -9 0 -7 -1 -8 -7 -8 -5 0 -7 -2 -7 -8 l0 -5 26 0 c16 0 25 0 25 -1 0 -1 17 -1 50 -1 43 0 49 0 49 -1 0 -2 2 -2 9 -2 7 0 9 0 9 2 0 1 22 1 190 1 l189 0 0 4 c0 4 0 4 2 3 2 -1 507 -1 507 0 0 1 1 1 2 1 8 0 7 7 -7 45 -11 33 -12 36 -10 36 0 0 3 1 5 3 l3 4 -2 0 c-3 1 32 41 37 44 4 2 436 2 440 0 5 -3 40 -43 37 -44 l-2 0 3 -4 c2 -2 5 -3 5 -3 2 0 1 -3 -11 -37 -14 -40 -15 -44 -6 -44 1 0 3 0 4 -1 0 -1 23 -1 65 -1 57 0 65 0 65 -1 0 -1 1 -2 3 -2 1 0 2 1 2 2 0 1 7 1 59 1 39 0 60 0 61 1 2 1 2 1 2 -1 0 -3 1 -2 10 5 8 7 8 8 6 8 -3 0 -1 2 15 17 17 14 19 16 19 13 0 -2 1 -1 10 6 9 8 9 9 6 9 -2 0 -2 1 8 10 16 13 18 21 10 28 l-4 4 -147 0 -147 0 -25 31 c-14 17 -27 32 -28 33 -4 2 -476 2 -480 0z M312 344 c-1 -1 -3 -3 -4 -5 -1 -2 -2 -4 -2 -4 -7 -3 -1 -3 79 -3 80 0 86 0 79 3 0 0 -1 2 -2 4 -1 2 -3 4 -5 5 -3 1 -142 1 -145 0z M305 327 c0 -1 0 -2 1 -2 1 0 1 -1 1 -2 0 -1 -1 -2 -1 -2 -2 0 -2 -2 -2 -11 0 -9 0 -11 2 -11 1 0 1 -5 1 -36 0 -38 0 -40 6 -42 3 -1 141 -1 144 0 6 2 6 3 6 55 0 32 0 49 1 49 1 0 1 1 1 2 0 1 -10 1 -80 1 -70 0 -80 0 -80 -1z m85 -22 l0 -5 -5 0 -5 0 0 5 0 5 5 0 5 0 0 -5z M2032 259 c-4 -2 -7 -9 -3 -9 0 0 1 0 1 -1 0 -1 -1 -1 -1 -1 -2 0 -3 -19 -1 -23 l1 -3 14 0 15 0 1 4 c0 3 0 3 1 1 1 -6 3 -1 3 11 0 16 0 19 -4 21 -4 3 -23 3 -27 0z', 'M993 802 c-5 -3 -7 -11 -5 -19 l1 -3 61 0 61 0 1 3 c3 8 0 16 -5 19 -5 2 -110 1 -114 0z M736 752 c-2 -1 -2 -2 -2 -20 l1 -18 2 -2 c5 -3 8 0 9 6 l0 5 2 -3 c5 -6 7 -6 46 -6 31 0 36 0 36 -1 0 -1 1 -2 2 -2 0 0 1 1 1 2 0 1 11 1 92 1 81 0 92 0 92 -1 0 -1 1 -2 2 -2 0 0 1 1 1 2 0 1 48 1 423 1 472 0 428 -1 434 6 l2 3 0 -5 c1 -6 4 -9 9 -6 l3 2 0 19 0 18 -3 2 c-5 3 -8 0 -9 -6 l0 -5 -2 3 c-1 1 -4 3 -6 4 -7 3 -1110 3 -1117 0 -2 -1 -5 -3 -6 -5 l-2 -2 0 4 c0 7 -5 10 -10 6z M883 690 c-10 -4 -9 -4 -13 -13 l-3 -8 0 -54 0 -53 3 -8 c4 -10 4 -10 14 -14 l8 -3 33 0 34 0 8 3 c9 4 9 4 13 14 l3 8 0 53 0 54 -3 8 c-4 9 -4 9 -13 13 l-8 3 -34 0 -34 0 -8 -3z m78 -12 c4 -2 6 -3 8 -8 l2 -5 0 -50 0 -49 -2 -6 c-2 -5 -4 -6 -8 -8 l-4 -2 -32 0 -31 0 -5 2 c-5 2 -6 3 -8 8 l-2 6 0 50 1 51 2 4 c5 10 63 15 79 7z M893 557 l0 -5 32 0 32 0 0 5 0 4 -32 0 -32 0 0 -4z M1971 652 c-2 -3 -1 -128 1 -129 3 -2 6 1 6 5 0 2 0 3 1 4 1 0 1 2 1 4 0 3 0 4 2 4 0 0 1 1 1 2 0 0 -1 1 -1 1 -2 0 -2 6 -2 50 0 32 0 50 -1 51 -1 0 -1 1 -1 3 0 4 -4 8 -7 5z M582 617 l-8 -3 -3 -9 -4 -9 0 -46 0 -46 4 -9 3 -9 8 -3 8 -3 87 0 88 0 8 3 8 3 3 9 4 9 0 46 0 46 -4 9 -3 9 -8 3 -8 3 -88 0 -87 0 -8 -3z m183 -11 c5 -2 6 -3 8 -8 l3 -6 0 -42 0 -41 -3 -7 c-4 -11 2 -10 -95 -10 -98 0 -92 -1 -96 10 l-3 7 0 41 0 42 3 6 c4 11 -2 10 95 10 82 0 83 0 88 -2z M619 499 l0 -5 59 0 58 0 0 5 0 4 -58 0 -59 0 0 -4z M1207 617 l-8 -3 -3 -9 -4 -9 0 -46 0 -46 4 -9 3 -9 8 -3 8 -3 100 0 100 0 8 3 8 3 3 9 4 9 0 46 0 46 -4 9 -3 9 -8 3 -8 3 -100 0 -100 0 -8 -3z m208 -11 c5 -2 6 -3 8 -8 l3 -6 0 -42 0 -41 -3 -7 c-4 -11 3 -10 -108 -10 -111 0 -104 -1 -108 10 l-3 7 0 41 0 42 3 6 c4 11 -4 10 108 10 94 0 95 0 100 -2z M1251 499 l0 -5 64 0 64 0 0 5 0 4 -64 0 -64 0 0 -4z M1589 617 l-8 -3 -3 -8 -3 -9 0 -47 0 -47 3 -9 3 -8 8 -3 9 -3 115 0 114 0 9 3 8 3 3 8 3 9 0 47 0 47 -3 9 -3 8 -8 3 -9 3 -115 0 -115 0 -8 -3z m239 -11 c10 -4 10 -5 10 -56 0 -51 0 -52 -10 -56 l-6 -2 -110 0 -109 0 -6 2 c-10 4 -10 5 -10 56 0 66 -17 58 125 58 l110 0 6 -2z M1641 499 l0 -5 72 0 71 0 0 5 0 4 -71 0 -72 0 0 -4z M989 480 c0 -1 0 -10 0 -21 l1 -19 5 0 6 0 0 20 0 21 -6 0 c-3 0 -5 0 -6 -1z M2007 437 l0 -24 2 0 3 -1 -3 0 c-3 0 -3 -14 0 -14 1 0 2 0 2 -1 0 -1 -1 -1 -2 -1 -2 0 -2 -1 -2 -6 0 -6 0 -7 2 -7 1 0 2 -1 2 -2 0 -1 -1 -2 -2 -2 -2 0 -2 -1 -2 -6 0 -6 0 -7 2 -7 2 0 2 -1 2 -3 0 -2 0 -3 -2 -3 -2 0 -2 -1 -2 -5 0 -4 0 -5 2 -5 2 0 2 -1 2 -3 0 -2 0 -3 -2 -3 -2 0 -2 -1 -2 -6 0 -6 0 -7 2 -7 1 0 2 -1 2 -2 0 -1 -1 -2 -2 -2 -2 0 -2 -1 -2 -6 0 -6 0 -7 2 -7 1 0 2 0 2 -1 0 -1 -1 -1 -2 -1 -3 0 -3 -14 0 -14 l3 -1 -3 0 -2 0 0 -23 0 -24 12 0 c11 0 11 0 12 2 3 9 27 8 29 -1 0 -4 5 -6 5 -2 0 1 2 1 9 1 l9 0 0 27 c0 26 0 27 -2 27 -1 0 -2 0 -2 1 0 1 1 1 2 1 2 0 2 1 2 7 0 5 0 6 -2 6 -1 0 -2 1 -2 2 0 1 1 2 2 2 2 0 2 1 2 6 0 5 0 6 -2 6 -2 0 -2 1 -2 3 0 2 0 3 2 3 2 0 2 1 2 6 0 4 0 5 -2 5 -2 0 -2 1 -2 3 0 2 0 3 2 3 2 0 2 1 2 6 0 4 0 5 -2 5 -2 0 -2 1 -2 3 0 2 0 3 2 3 2 0 2 1 2 6 0 5 0 6 -2 6 -1 0 -2 1 -2 2 0 1 1 2 2 2 2 0 2 1 2 7 0 5 0 6 -2 6 -1 0 -2 0 -2 1 0 1 1 1 2 1 2 0 2 1 2 27 l0 27 -16 0 -17 0 0 -2 c0 -3 0 -3 -5 -3 -5 0 -5 0 -5 3 l0 2 -16 0 -17 0 0 -23z M1970 382 c0 -41 -1 -75 -1 -76 -1 -2 1 -4 4 -3 3 1 5 5 5 10 0 2 1 4 1 6 1 1 2 4 2 6 0 2 -1 5 -2 6 -1 4 -1 13 1 16 0 2 1 5 1 11 0 5 -1 8 -1 10 -1 1 -2 5 -2 7 0 2 1 6 2 7 2 4 2 56 0 61 -1 2 -2 5 -2 7 -1 4 -3 7 -6 7 -2 0 -2 -2 -2 -75z M269 355 l0 -9 -22 0 -22 0 0 -3 c0 -3 0 -4 -1 -4 -1 0 -2 -1 -2 -1 0 -2 2 -2 9 -2 6 0 8 0 8 2 0 1 3 1 18 1 11 0 18 0 18 1 0 1 1 1 3 1 l3 0 0 12 0 11 -6 0 -6 0 0 -9z M1811 348 l0 -4 9 0 9 0 0 4 0 3 -9 0 -9 0 0 -3z M654 333 l0 -4 9 0 8 0 0 4 0 3 -8 0 -9 0 0 -3z M305 330 l0 -5 80 0 80 0 0 5 0 5 -80 0 -80 0 0 -5z M1246 290 l-5 0 0 -5 1 -4 -4 0 c-4 0 -4 0 -5 3 -1 5 -12 4 -11 -1 0 -3 -8 -5 -10 -2 0 1 -1 1 -2 0 -1 -1 -19 -1 -49 -1 -33 0 -47 0 -48 -1 0 -1 -2 -2 -4 -3 l-4 -1 13 -37 c14 -39 13 -37 11 -44 -1 -2 -1 -2 5 -2 5 0 5 0 5 -2 -8 -18 2 -63 19 -88 56 -83 185 -63 215 32 2 7 2 7 4 0 30 -95 159 -115 215 -32 17 25 27 70 19 88 0 2 0 2 6 2 l6 0 -2 3 -3 3 13 38 14 39 -4 1 c-2 1 -4 2 -4 3 -1 1 -15 1 -48 1 -30 0 -48 0 -49 1 -1 1 -2 1 -2 0 -2 -3 -10 -1 -10 2 1 5 -10 6 -11 1 -1 -3 -1 -3 -5 -3 l-4 0 1 5 0 4 -4 0 c-2 0 -5 0 -6 1 -2 0 -2 0 -2 -3 0 -5 -1 -6 -4 -6 -4 0 -5 1 -5 6 0 3 0 3 -2 3 -1 -1 -4 -1 -6 -1 l-4 0 0 -4 1 -5 -4 0 c-4 0 -4 0 -5 3 -1 5 -12 4 -11 -1 0 -3 -8 -5 -10 -2 0 1 -1 1 -2 0 -1 -1 -26 -1 -70 -1 -44 0 -69 0 -70 1 -1 1 -2 1 -2 0 -2 -3 -10 -1 -10 2 1 5 -10 6 -11 1 -1 -3 -1 -3 -5 -3 l-4 0 1 5 0 4 -4 0 c-2 0 -5 0 -6 1 -2 0 -2 0 -2 -3 0 -5 -1 -6 -4 -6 -4 0 -5 1 -5 6 0 2 0 3 -1 3 -1 0 -4 -1 -6 -1z m25 -58 c23 -4 44 -26 49 -50 l2 -12 -2 -12 c-5 -25 -26 -46 -51 -51 l-11 -2 -11 2 c-26 5 -47 26 -52 51 l-2 12 2 12 c5 28 39 56 64 52 1 0 7 -1 12 -2z m235 0 c23 -4 44 -26 49 -50 l2 -12 -2 -12 c-5 -25 -26 -46 -51 -51 l-11 -2 -11 2 c-26 5 -47 26 -52 51 l-2 12 2 12 c5 28 39 56 64 52 1 0 7 -1 12 -2z M1238 225 c-21 -9 -21 -8 -2 -26 13 -13 14 -14 17 -14 l3 1 5 18 c9 32 6 34 -23 21z M1276 217 c-12 -43 -14 -40 16 -32 l18 4 0 4 c0 1 -2 7 -4 12 l-4 9 -8 4 c-5 2 -10 4 -13 4 l-4 0 -1 -5z M1203 190 c-13 -30 -11 -32 20 -24 l19 5 0 4 c0 5 -25 31 -30 31 l-3 0 -6 -16z M1291 174 l-18 -5 0 -4 c0 -5 25 -31 30 -31 l3 0 6 16 c13 30 11 32 -21 24z M1222 155 l-17 -4 0 -4 c0 -1 2 -7 4 -12 l4 -9 8 -4 c5 -2 10 -4 13 -4 l4 0 1 5 c12 43 14 40 -17 32z M1259 154 c-8 -24 -11 -43 -7 -45 6 -3 41 10 41 15 0 8 -32 36 -34 30z M1473 225 c-21 -9 -21 -8 -2 -26 13 -13 14 -14 17 -14 l3 1 5 18 c9 32 6 34 -23 21z M1511 217 c-12 -43 -14 -40 16 -32 l18 4 0 4 c0 1 -2 7 -4 12 l-4 9 -8 4 c-5 2 -10 4 -13 4 l-4 0 -1 -5z M1438 190 c-13 -30 -11 -32 20 -24 l19 5 0 4 c0 5 -25 31 -30 31 l-3 0 -6 -16z M1526 174 l-18 -5 0 -4 c0 -5 25 -31 30 -31 l3 0 6 16 c13 30 11 32 -21 24z M1457 155 l-17 -4 0 -4 c0 -1 2 -7 4 -12 l4 -9 8 -4 c5 -2 10 -4 13 -4 l4 0 1 5 c12 43 14 40 -17 32z M1494 154 c-8 -24 -11 -43 -7 -45 6 -3 41 10 41 15 0 8 -32 36 -34 30z M80 264 c-1 -1 -1 -7 -1 -21 0 -16 0 -19 -1 -19 -1 0 -2 -1 -2 -1 0 -2 1 -2 3 -2 2 0 5 -1 6 -1 3 -2 9 -2 9 -1 0 1 -1 1 -1 2 -2 0 -2 3 -2 21 0 23 0 23 -6 23 -2 0 -4 -1 -5 -1z M1939 242 l-7 -5 0 -8 0 -7 53 0 c47 0 52 0 50 2 -4 2 -5 5 -5 15 l0 9 -42 0 -43 0 -6 -6z M221 230 c0 -1 -1 -2 -2 -4 -1 -1 -2 -4 -2 -6 l0 -4 13 0 13 0 0 4 c0 2 -1 5 -2 6 -1 2 -2 3 -2 4 0 1 -2 2 -9 2 -7 0 -9 -1 -9 -2z M1755 163 l0 -46 3 0 2 0 0 46 0 45 -2 0 -3 0 0 -45z M1888 197 l-6 -5 0 -8 0 -7 13 0 13 0 0 13 0 13 -7 0 -6 0 -7 -6z M842 175 l0 -6 83 0 83 0 0 6 0 6 -83 0 -83 0 0 -6z M225 118 c0 -1 -1 -2 -3 -2 -7 0 -18 -10 -21 -20 -13 -38 43 -58 58 -20 6 16 -7 40 -21 40 -2 0 -3 1 -3 2 0 0 -1 1 -1 1 -2 0 -2 -2 -2 -11 l0 -11 4 -4 c6 -6 2 -17 -6 -17 -8 0 -12 11 -6 17 l4 4 0 11 c0 9 0 11 -1 11 -1 0 -2 -1 -2 -1z', 'M600 790 l0 -5 188 0 187 0 0 5 0 4 -187 0 -188 0 0 -4z M1650 790 l0 -5 113 0 112 0 0 5 0 4 -112 0 -113 0 0 -4z M887 682 c-5 -2 -6 -4 -8 -8 l-2 -4 -1 -54 0 -53 2 -6 c2 -5 3 -6 8 -8 l5 -2 34 0 35 0 4 2 c4 2 6 3 8 8 l2 6 0 52 0 53 -2 5 c-2 5 -4 6 -8 8 l-4 3 -34 0 c-33 0 -34 0 -39 -2z m67 -125 c0 -2 -4 -2 -29 -2 -25 0 -29 0 -29 2 0 1 4 1 29 1 25 0 29 0 29 -1z M1978 588 c0 -38 0 -57 1 -56 1 0 1 20 1 56 0 35 0 55 -1 56 -1 0 -1 -19 -1 -56z M586 609 c-4 -2 -5 -3 -7 -8 l-3 -6 0 -45 0 -44 3 -7 c4 -11 -2 -10 99 -10 100 0 94 -1 98 10 l3 7 0 44 0 45 -3 6 c-4 11 2 10 -99 10 -83 0 -86 0 -91 -2z m147 -110 c0 -2 -7 -2 -55 -2 -49 0 -56 0 -56 2 0 1 7 1 56 1 48 0 55 0 55 -1z M1211 609 c-4 -2 -5 -3 -7 -8 l-3 -6 0 -45 0 -44 3 -7 c4 -11 -4 -10 111 -10 115 0 107 -1 111 10 l3 7 0 44 0 45 -3 6 c-4 11 4 10 -111 10 -96 0 -99 0 -104 -2z m165 -110 c0 -2 -7 -2 -61 -2 -54 0 -61 0 -61 2 0 1 7 1 61 1 54 0 61 0 61 -1z M1593 609 c-9 -4 -9 -5 -9 -59 0 -55 0 -55 10 -59 l6 -2 112 0 113 0 6 2 c10 4 10 4 10 59 0 55 0 55 -10 59 l-6 2 -113 0 c-112 0 -114 0 -119 -2z m188 -110 c0 -2 -8 -2 -68 -2 -61 0 -69 0 -69 2 0 1 8 1 69 1 60 0 68 0 68 -1z', 'M1037 519 c-2 -3 -1 -127 1 -128 6 -4 5 -5 6 63 0 65 0 66 -4 66 -1 0 -2 -1 -3 -1z M221 284 l0 -55 3 -1 c1 0 4 0 6 0 2 0 5 0 6 0 l3 1 0 55 0 55 -9 0 -9 0 0 -55z M301 310 l0 -11 3 0 3 0 0 11 0 11 -3 0 -3 0 0 -11z M377 305 l0 -8 8 0 8 0 0 8 0 8 -8 0 -8 0 0 -8z M1243 236 c-18 -4 -30 -13 -41 -29 l-8 -11 -2 -13 -3 -13 3 -13 2 -13 8 -11 c7 -11 8 -12 19 -19 l12 -8 12 -2 12 -2 13 2 13 2 11 8 c11 7 12 8 19 19 l8 11 2 13 3 13 -3 13 -2 13 -8 11 c-16 25 -41 35 -70 29z m17 -8 c2 -1 3 -2 3 -3 0 -4 15 -10 17 -7 1 1 2 1 10 -3 l9 -4 4 -9 c5 -11 4 -10 2 -10 -3 -1 4 -17 7 -17 2 0 3 0 3 -3 2 -4 -11 -36 -14 -34 -1 2 -1 1 -3 -3 -1 -3 -3 -4 -6 -6 -5 -1 -5 -1 -4 -3 3 -2 -29 -16 -33 -14 -2 1 -3 2 -3 3 0 4 -15 10 -17 7 -1 -1 -2 -1 -10 3 l-9 4 -4 9 c-5 11 -4 10 -2 10 3 1 -4 17 -7 17 -2 0 -3 0 -3 3 -2 4 11 36 14 34 1 -2 1 -1 3 3 1 3 3 4 6 6 5 1 5 1 4 3 -3 3 29 16 33 14z M1250 182 c-8 -4 -7 -20 1 -24 11 -4 19 1 19 12 0 11 -9 16 -20 12z M1478 236 c-18 -4 -30 -13 -41 -29 l-8 -11 -2 -13 -3 -13 3 -13 2 -13 8 -11 c7 -11 8 -12 19 -19 l12 -8 12 -2 12 -2 13 2 13 2 11 8 c11 7 12 8 19 19 l8 11 2 13 3 13 -3 13 -2 13 -8 11 c-16 25 -41 35 -70 29z m17 -8 c2 -1 3 -2 3 -3 0 -4 15 -10 17 -7 1 1 2 1 10 -3 l9 -4 4 -9 c5 -11 4 -10 2 -10 -3 -1 4 -17 7 -17 2 0 3 0 3 -3 2 -4 -11 -36 -14 -34 -1 2 -1 1 -3 -3 -1 -3 -3 -4 -6 -6 -5 -1 -5 -1 -4 -3 3 -2 -29 -16 -33 -14 -2 1 -3 2 -3 3 0 4 -15 10 -17 7 -1 -1 -2 -1 -10 3 l-9 4 -4 9 c-5 11 -4 10 -2 10 3 1 -4 17 -7 17 -2 0 -3 0 -3 3 -2 4 11 36 14 34 1 -2 1 -1 3 3 1 3 3 4 6 6 5 1 5 1 4 3 -3 3 29 16 33 14z M1485 182 c-8 -4 -7 -20 1 -24 11 -4 19 1 19 12 0 11 -9 16 -20 12z M30 222 c-11 -5 -11 -29 1 -34 5 -2 49 -3 45 -1 -5 3 -1 9 6 9 5 0 6 1 6 8 0 4 2 9 5 9 5 0 2 6 -4 9 -6 3 -52 3 -59 0z M221 155 c0 -28 0 -29 2 -29 2 0 2 -1 2 -13 l0 -13 -3 -3 c-9 -7 -6 -21 5 -24 13 -4 23 15 11 24 l-3 3 0 13 c0 12 0 13 2 13 2 0 2 1 2 29 l0 29 -9 0 -9 0 0 -29z', 'M1259 208 c-3 -10 -5 -18 -6 -19 0 -1 -5 3 -14 12 l-14 14 -5 -1 c-3 -2 -4 -3 -6 -6 l-2 -4 14 -15 c7 -8 13 -14 13 -14 0 -1 -8 -3 -18 -6 -22 -5 -20 -4 -17 -13 4 -9 2 -9 23 -3 20 5 19 7 13 -14 -3 -10 -5 -18 -5 -18 0 -1 16 -7 16 -7 1 0 3 8 5 18 3 10 5 18 6 19 0 1 5 -3 14 -12 l14 -14 5 1 c3 2 4 3 6 6 l2 5 -14 14 c-7 8 -13 14 -13 14 0 1 8 3 18 6 22 5 20 4 17 13 -4 9 -2 9 -23 3 -20 -5 -19 -7 -13 14 3 10 5 18 5 18 0 1 -15 7 -16 7 0 0 -3 -8 -5 -18z m2 -29 c9 -4 8 -15 0 -18 -12 -4 -19 13 -8 18 4 1 4 1 8 0z M1494 208 c-3 -10 -5 -18 -6 -19 0 -1 -5 3 -14 12 l-14 14 -5 -1 c-3 -2 -4 -3 -6 -6 l-2 -4 14 -15 c7 -8 13 -14 13 -14 0 -1 -8 -3 -18 -6 -22 -5 -20 -4 -17 -13 4 -9 2 -9 23 -3 20 5 19 7 13 -14 -3 -10 -5 -18 -5 -18 0 -1 16 -7 16 -7 1 0 3 8 5 18 3 10 5 18 6 19 0 1 5 -3 14 -12 l14 -14 5 1 c3 2 4 3 6 6 l2 5 -14 14 c-7 8 -13 14 -13 14 0 1 8 3 18 6 22 5 20 4 17 13 -4 9 -2 9 -23 3 -20 -5 -19 -7 -13 14 3 10 5 18 5 18 0 1 -15 7 -16 7 0 0 -3 -8 -5 -18z m2 -29 c9 -4 8 -15 0 -18 -12 -4 -19 13 -8 18 4 1 4 1 8 0z', 'M500 442 c1 -3 1 -6 1 -7 0 0 290 -5 307 -5 2 0 2 3 1 5 -1 0 -66 3 -147 6 -80 4 -149 7 -154 7 l-8 1 0 -7z M1066 430 c-1 -3 0 -5 2 -5 1 0 145 -2 320 -5 175 -2 325 -4 333 -4 12 0 14 0 14 -1 0 -1 1 -2 2 -2 1 0 1 1 1 5 0 3 0 4 -1 4 -1 0 -2 -1 -2 -2 0 -1 -3 -1 -25 -1 -165 5 -644 12 -644 11z M1902 415 c0 -4 0 -5 2 -5 0 0 1 1 1 2 0 1 4 1 28 1 35 0 34 2 -1 2 -22 1 -27 1 -27 3 0 0 -1 1 -1 1 -2 0 -2 -1 -2 -4z', 'M1336 825 c-13 -7 -16 -36 -3 -43 4 -3 230 -3 234 0 13 7 10 36 -3 43 l-6 3 -108 0 -107 0 -7 -3z M598 766 c-1 -3 -1 -4 1 -5 2 -3 1315 -3 1317 0 2 1 2 2 1 5 -2 3 -1317 3 -1319 0z M830 500 c0 -190 0 -214 2 -214 1 0 1 24 1 214 0 190 0 214 -1 214 -2 0 -2 -24 -2 -214z M1017 500 c0 -171 0 -214 1 -214 2 1 3 428 1 428 -2 0 -2 -24 -2 -214z M781 685 c0 -1 -1 -3 -1 -5 0 -6 1 -6 18 -6 16 0 17 0 17 6 0 6 -1 6 -17 6 -11 0 -16 0 -17 -1z M1741 434 c-6 -7 -9 -15 -4 -15 1 0 1 1 1 4 0 3 1 4 5 9 l6 5 71 0 72 0 5 -5 c5 -5 5 -6 5 -11 0 -8 3 -7 3 1 0 6 0 6 -6 12 l-7 6 -72 0 -73 0 -6 -6z M1735 379 l0 -37 6 -6 7 -6 72 0 73 0 6 6 6 7 0 35 c0 30 0 35 -1 35 -2 0 -2 -5 -2 -35 l0 -35 -5 -5 -6 -5 -71 0 -71 0 -6 5 -5 6 0 36 c0 32 0 36 -1 36 -2 0 -2 -4 -2 -37z M568 409 l-6 -7 0 -37 0 -38 6 -6 7 -6 88 0 88 0 6 6 6 7 0 37 0 38 -6 6 -7 6 -88 0 -88 0 -6 -6z m187 -2 l5 -5 0 -37 0 -37 -6 -5 -6 -6 -86 0 -86 0 -5 6 -6 6 0 36 0 36 5 6 5 5 87 0 87 0 6 -5z M1978 325 c0 -7 0 -8 1 -7 1 1 2 4 2 7 0 3 -1 6 -2 7 -1 1 -1 0 -1 -7z M2060 238 l0 -13 3 0 2 0 0 13 0 12 -2 0 -3 0 0 -12z', 'M1967 744 c-3 -5 0 -10 5 -10 l4 1 0 5 0 6 -4 0 c-3 0 -4 0 -5 -2z M1978 413 c0 -30 0 -33 2 -31 1 2 1 8 1 31 0 22 0 28 -1 30 -2 2 -2 -1 -2 -30z M1928 308 c-5 -4 -1 -8 10 -8 8 0 11 1 11 5 0 4 -3 5 -11 5 -7 0 -9 0 -10 -2z', 'M1978 358 c0 -12 0 -13 2 -11 0 2 1 5 1 11 0 5 -1 8 -1 10 -2 2 -2 1 -2 -10z M541 309 c-3 -1 -3 -7 0 -8 6 -3 20 -1 20 4 0 5 -14 7 -20 4z M786 309 c-3 -1 -3 -7 0 -8 6 -3 20 -1 20 4 0 5 -14 7 -20 4z'],
    mrear: ['M1064 782 c0 -2 -12 -2 -97 -2 l-98 0 -4 -4 c-7 -6 -7 -6 -8 -36 0 -23 0 -27 -2 -28 -1 -1 -2 -3 -2 -18 0 -14 0 -17 -2 -16 -1 0 -1 -4 -1 -30 0 -30 0 -31 2 -31 2 0 2 -1 2 -67 0 -66 0 -67 -2 -67 -1 0 -2 -1 -2 -1 0 -1 1 -2 2 -2 1 0 1 -2 1 -10 0 -8 0 -10 -1 -9 -3 1 -3 -64 0 -66 1 -1 1 -7 1 -52 0 -28 0 -51 0 -51 1 0 1 -16 1 -36 l0 -36 296 0 296 0 0 37 c0 33 0 38 -1 38 -2 0 -2 6 -2 50 0 44 0 50 2 50 1 0 1 4 1 30 0 26 0 30 -1 30 -2 0 -2 2 -2 14 0 13 0 14 2 13 1 -1 1 7 1 68 0 61 0 69 -1 68 -2 -1 -2 8 -2 74 -1 84 0 78 -8 84 l-4 4 -101 0 c-87 0 -100 0 -98 2 2 1 -9 1 -83 1 -74 0 -85 0 -85 -1z m-146 -42 l0 -3 -8 0 -8 0 0 3 0 3 8 0 8 0 0 -3z m480 0 l0 -3 -8 0 -8 0 0 3 0 3 8 0 8 0 0 -3z m-104 -108 c9 -4 9 -4 13 -13 l3 -8 0 -48 0 -48 -3 -8 c-4 -10 -4 -10 -13 -14 l-8 -3 -136 0 -135 0 -8 3 c-10 4 -10 4 -14 14 l-3 8 0 48 0 48 3 8 c4 9 3 9 13 13 l8 3 136 0 136 0 8 -3z m-385 -208 c2 -1 3 -2 3 -3 1 -3 1 -139 0 -142 -1 -6 -23 -6 -24 0 -1 3 -1 139 0 142 1 4 13 6 21 3z m500 0 c2 -1 3 -2 3 -3 1 -3 1 -139 0 -142 -1 -6 -23 -6 -24 0 -1 3 -1 139 0 142 1 4 13 6 21 3z m-214 -154 l0 -13 -45 0 -45 0 0 13 0 13 45 0 45 0 0 -13z M854 733 c0 -7 0 -7 1 -4 1 2 1 5 0 7 -1 3 -1 3 -1 -3z', 'M854 223 c-2 -1 -2 -5 -2 -28 0 -29 0 -29 5 -31 2 0 3 -1 4 -3 2 -4 4 -4 50 -4 38 0 44 0 44 -1 0 -1 -1 -2 -2 -2 -2 0 -2 -1 -2 -3 0 -3 0 -4 2 -4 0 0 1 1 1 2 0 1 1 1 4 1 3 0 4 0 4 -1 0 -1 1 -2 2 -2 1 0 1 1 1 5 l0 5 185 0 185 0 0 -5 c0 -4 0 -5 2 -5 0 0 1 1 1 2 0 0 1 1 2 1 1 0 2 -1 2 -1 0 -1 1 -2 2 -2 0 0 1 1 1 2 0 1 1 2 2 2 2 0 2 1 2 3 l0 3 42 0 c44 0 46 0 48 4 1 2 2 3 4 3 5 2 5 2 5 31 0 23 0 27 -2 28 -1 2 -3 2 -3 1 0 -1 -59 -1 -293 -1 -234 0 -293 0 -293 1 0 1 -2 1 -3 -1z', 'M1059 788 c0 -1 1 -2 2 -2 0 0 2 -1 2 -3 1 -3 2 -3 6 -3 5 0 6 3 1 5 -1 0 -2 2 -3 2 0 3 -8 3 -8 1z M832 750 c-5 -2 -11 -7 -12 -13 -4 -18 18 -30 30 -17 13 13 0 35 -18 30z M854 650 l0 -30 -1 28 c0 25 0 29 -2 30 -2 1 -5 -3 -5 -6 0 -2 0 -3 -1 -3 -1 -1 -1 -23 -1 -64 0 -54 0 -62 -1 -62 -1 0 -2 -1 -2 -1 0 -1 1 -2 1 -2 2 0 3 -8 3 -26 0 -12 0 -14 -1 -14 -1 0 -2 -1 -2 -1 0 -1 1 -2 2 -2 1 0 1 -1 1 -3 0 -2 0 -4 1 -4 1 -1 1 -2 1 -4 0 -3 3 -6 5 -6 1 0 2 -1 2 -1 0 -1 1 -2 2 -2 2 0 1 201 -1 203 -1 1 -1 -8 -1 -30z M1003 635 c-10 -4 -9 -4 -13 -13 l-3 -8 0 -51 0 -51 3 -8 c4 -10 4 -10 14 -14 l8 -3 138 0 139 0 8 3 c9 4 9 4 13 14 l3 8 0 51 0 51 -3 8 c-4 9 -4 9 -13 13 l-8 3 -139 0 -139 0 -8 -3z m287 -11 c5 -2 6 -4 8 -8 l3 -4 0 -49 0 -49 -3 -5 c-2 -4 -3 -6 -8 -8 l-5 -2 -135 0 -134 0 -6 2 c-5 2 -6 4 -8 8 l-2 5 0 49 0 49 2 4 c2 4 3 6 8 8 l6 2 134 0 135 0 5 -2z M1066 507 l0 -5 84 0 84 0 0 5 0 4 -84 0 -84 0 0 -4z M1445 618 c-3 -3 -3 -134 0 -136 3 -4 8 -1 8 4 0 2 0 3 1 4 1 0 1 2 1 4 0 2 0 3 2 3 0 0 1 1 1 2 0 0 -1 1 -1 1 -2 0 -2 7 -2 55 0 35 0 55 -1 56 -1 0 -1 1 -1 3 0 5 -5 8 -8 4z M854 428 c0 -23 0 -36 1 -36 1 0 1 12 1 35 0 23 0 36 -1 37 -1 0 -1 -12 -1 -36z M844 459 c-1 -2 1 -57 2 -59 1 -2 5 -5 7 -5 0 0 0 15 0 33 l0 33 -4 0 c-3 0 -4 0 -5 -2z M1443 425 l0 -30 2 0 c9 0 10 3 10 30 0 27 -1 30 -10 30 l-2 0 0 -30z M888 427 c-2 -1 -3 -2 -3 -3 -1 -3 -1 -145 0 -148 1 -6 29 -6 30 0 1 3 1 145 0 148 -1 4 -19 6 -27 3z m17 -16 c2 -1 3 -54 1 -57 -1 -2 -9 -3 -11 -1 -2 2 -3 55 -1 58 2 2 9 3 11 0z m1 -75 c6 -9 -4 -25 -11 -18 -2 2 -3 15 -1 18 2 2 10 2 12 0z M1388 427 c-2 -1 -3 -2 -3 -3 -1 -3 -1 -145 0 -148 1 -6 29 -6 30 0 1 3 1 145 0 148 -1 4 -19 6 -27 3z m17 -16 c2 -1 3 -54 1 -57 -1 -1 -3 -1 -6 -1 -3 0 -5 0 -6 1 -1 2 -1 55 0 57 2 2 9 3 11 0z m0 -75 c6 -5 2 -18 -5 -18 -6 0 -10 11 -6 18 2 2 9 3 11 0z M854 297 c0 -1 0 -2 -1 -2 -1 0 -1 -9 -1 -25 l0 -25 -5 0 -5 0 0 -27 c0 -26 0 -27 2 -27 1 0 2 0 2 -1 0 -1 -1 -1 -2 -1 -2 0 -2 -1 -2 -6 0 -6 0 -7 2 -7 1 0 2 -1 2 -2 0 -1 -1 -2 -2 -2 -2 0 -2 -1 -2 -6 0 -5 0 -6 2 -6 2 0 2 -1 2 -3 0 -2 0 -3 -2 -3 -2 0 -2 -1 -2 -5 0 -5 0 -6 2 -6 2 0 2 -1 2 -3 0 -2 0 -3 -2 -3 -2 0 -2 -1 -2 -5 0 -5 0 -6 2 -6 2 0 2 -1 2 -3 0 -2 0 -3 -2 -3 -2 0 -2 -1 -2 -6 0 -5 0 -6 2 -6 1 0 2 -1 2 -2 0 -1 -1 -2 -2 -2 -2 0 -2 -1 -2 -6 0 -6 0 -7 2 -7 1 0 2 0 2 -1 0 -1 -1 -1 -2 -1 -2 0 -2 -1 -2 -27 l0 -27 17 0 16 0 0 3 c0 2 0 2 4 2 3 0 3 0 3 -2 l0 -3 18 0 18 0 0 3 c0 2 0 2 4 2 3 0 3 0 3 -2 l0 -3 17 0 16 0 0 23 0 24 -2 0 -2 1 2 0 c3 0 3 14 0 14 -1 0 -2 0 -2 1 0 1 1 1 2 1 2 0 2 1 2 7 0 5 0 6 -2 6 -1 0 -2 1 -2 2 0 1 1 2 2 2 2 0 2 1 2 7 0 5 0 6 -2 6 -2 0 -2 1 -2 3 0 2 0 3 2 3 2 0 2 1 2 5 0 4 0 5 -2 5 -2 0 -2 1 -2 3 0 2 0 3 2 3 2 0 2 1 2 5 l0 4 -44 0 c-46 0 -48 0 -50 4 -1 2 -2 3 -4 3 -5 2 -5 2 -5 28 0 18 0 24 1 25 2 2 2 78 -1 78 0 0 -1 -1 -1 -1z M1443 258 c0 -28 0 -37 1 -38 1 -1 1 -7 1 -25 0 -26 0 -26 -5 -28 -2 0 -3 -1 -4 -3 -2 -4 -4 -4 -48 -4 l-42 0 0 -3 c0 -2 0 -3 -2 -3 -2 0 -2 -1 -2 -5 0 -5 0 -6 2 -6 2 0 2 -1 2 -3 0 -2 0 -3 -2 -3 -2 0 -2 -1 -2 -5 0 -5 0 -6 2 -6 2 0 2 -1 2 -3 0 -2 0 -3 -2 -3 -2 0 -2 -1 -2 -6 0 -5 0 -6 2 -6 1 0 2 -1 2 -2 0 -1 -1 -2 -2 -2 -2 0 -2 -1 -2 -6 0 -6 0 -7 2 -7 1 0 2 0 2 -1 0 -1 -1 -1 -2 -1 -2 0 -2 -1 -2 -27 l0 -27 17 0 16 0 0 3 c0 2 0 2 4 2 3 0 3 0 3 -2 l0 -3 18 0 18 0 0 3 c0 2 0 2 4 2 3 0 3 0 3 -2 l0 -3 17 0 16 0 0 23 0 24 -2 0 -2 1 2 0 c3 0 3 14 0 14 -1 0 -2 0 -2 1 0 1 1 1 2 1 2 0 2 1 2 7 0 5 0 6 -2 6 -1 0 -2 1 -2 2 0 1 1 2 2 2 2 0 2 1 2 7 0 5 0 6 -2 6 -2 0 -2 1 -2 3 0 2 0 3 2 3 2 0 2 1 2 5 0 4 0 5 -2 5 -2 0 -2 1 -2 3 0 2 0 3 2 3 2 0 2 1 2 7 0 5 0 6 -2 6 -1 0 -2 1 -2 2 0 1 1 2 2 2 2 0 2 1 2 7 0 5 0 6 -2 6 -1 0 -2 0 -2 1 0 1 1 1 2 1 3 0 3 14 0 14 l-2 1 2 0 2 0 0 24 0 23 -5 0 -5 0 0 25 0 25 -2 0 -3 0 0 -37z M962 153 l0 -8 188 0 188 0 0 8 0 7 -188 0 -188 0 0 -7z', 'M1060 796 c0 -2 -7 -2 -55 -2 l-55 0 0 -4 0 -4 57 0 c50 0 57 0 57 -1 1 -2 11 -2 86 -2 75 0 85 0 86 2 0 1 7 1 57 1 l57 0 0 4 0 4 -55 0 c-48 0 -55 0 -55 2 0 1 -11 1 -90 1 -79 0 -90 0 -90 -1z M845 668 c-2 -3 0 -177 1 -178 1 -1 1 14 1 56 0 74 -1 124 -2 122z M1007 627 c-5 -2 -6 -4 -8 -8 l-2 -4 0 -52 0 -52 2 -5 c2 -4 3 -6 8 -8 l6 -2 137 0 138 0 5 2 c5 2 6 4 8 8 l3 5 0 52 0 52 -3 4 c-2 4 -3 6 -8 8 l-5 2 -138 0 -137 0 -6 -2z m224 -120 c0 -2 -10 -2 -81 -2 -71 0 -81 0 -81 2 0 1 10 1 81 1 71 0 81 0 81 -1z M1453 550 c0 -40 0 -61 1 -60 1 0 1 21 1 60 0 39 0 60 -1 61 -1 0 -1 -21 -1 -61z', '', '', 'M854 410 c0 -9 0 -11 1 -11 2 0 3 2 2 13 0 14 -3 13 -3 -2z', 'M1071 825 c-8 -4 -11 -10 -11 -23 l0 -8 90 0 90 0 0 8 c0 13 -3 19 -11 23 l-6 3 -73 0 -72 0 -7 -3z M1064 785 c0 -6 160 -8 169 -3 6 4 6 4 -83 4 -57 0 -86 0 -86 -1z M855 712 c-2 -1 -1 -93 1 -94 1 -1 1 4 1 47 0 26 0 48 -1 48 0 0 -1 0 -1 -1z M855 482 c-2 -2 -1 -64 1 -64 1 0 1 4 1 33 0 17 0 32 0 32 0 0 -1 -1 -2 -1z M854 349 c0 -47 0 -54 2 -54 1 0 1 7 1 54 0 46 0 53 -1 53 -2 0 -2 -7 -2 -53z M1102 270 l0 -16 48 0 48 0 0 16 0 16 -48 0 -48 0 0 -16z', 'M899 740 l0 -6 11 0 11 0 0 6 0 6 -11 0 -11 0 0 -6z M1379 740 l0 -6 11 0 11 0 0 6 0 6 -11 0 -11 0 0 -6z M893 415 c-3 -1 -3 -3 -3 -33 0 -35 -1 -33 11 -33 5 0 7 1 8 2 2 3 1 62 -1 63 -1 2 -12 3 -15 1z M1393 415 c-3 -1 -3 -3 -3 -32 0 -36 -1 -33 10 -33 6 0 8 0 9 1 2 3 1 62 -1 63 -1 2 -12 3 -15 1z', 'M893 340 c-3 -1 -3 -2 -3 -13 0 -13 0 -13 11 -13 9 1 9 1 9 14 0 12 -6 17 -17 12z M1393 340 c-3 -1 -3 -2 -3 -12 0 -13 0 -13 10 -13 10 0 10 -1 10 13 0 12 -6 17 -17 12z'],
    mside: ['M1039 782 c0 -2 -26 -2 -225 -2 l-226 0 -13 -8 -13 -8 -36 -68 c-35 -66 -36 -67 -38 -76 l-1 -9 4 -9 c3 -7 6 -11 25 -31 l21 -22 10 -5 11 -5 82 -4 c45 -3 83 -5 84 -5 3 0 3 0 2 -1 -1 -1 -1 -2 1 -2 2 -1 7 -1 8 1 1 1 3 1 7 1 l7 0 -5 -2 c-3 -2 -12 -13 -35 -39 -32 -37 -32 -37 -34 -35 -2 1 -2 1 -2 -3 1 -2 1 -8 2 -13 l0 -8 4 0 c3 0 6 4 37 39 42 48 30 42 91 42 l50 0 5 -5 5 -6 0 -43 0 -44 -5 -4 -5 -5 -92 0 c-89 0 -92 0 -93 -2 -6 -10 -17 -1 -17 14 0 8 0 10 -1 10 -1 0 -2 -1 -2 -1 0 -3 -29 -35 -33 -38 -3 -2 -25 -6 -84 -18 -94 -20 -84 -16 -98 -38 -6 -8 -12 -16 -13 -18 -2 -2 -3 -4 -3 -4 0 -1 -2 -4 -4 -8 -3 -4 -5 -8 -5 -12 -1 -4 -2 -6 -3 -6 -1 1 -1 0 0 -13 1 -10 2 -12 4 -8 0 1 1 -3 2 -10 1 -6 1 -12 2 -14 0 -3 0 -4 -1 -4 -1 0 -2 -1 -2 -1 0 -2 3 -2 18 0 17 3 17 3 23 -2 l5 -3 0 -30 c0 -26 0 -30 2 -30 0 0 1 1 1 2 0 1 2 1 13 1 10 0 12 0 12 -1 0 -9 3 1 5 17 l3 20 9 17 9 18 14 13 14 14 17 9 18 9 18 3 18 3 17 -3 18 -3 18 -9 18 -9 13 -14 14 -13 9 -18 9 -17 3 -20 2 -19 90 0 89 0 5 2 c7 3 14 16 9 16 -2 0 -2 2 -2 11 l0 11 3 -1 c1 -1 11 -1 22 -1 17 0 20 0 20 -1 0 -6 3 -1 3 5 1 4 1 8 2 8 1 1 70 2 290 2 l289 0 5 10 c4 10 5 11 18 25 l15 14 17 9 18 9 18 3 18 3 17 -3 18 -3 18 -9 18 -9 14 -14 c13 -14 14 -15 18 -25 l5 -10 91 0 c93 0 108 0 105 3 -2 1 -2 1 1 7 2 6 2 7 2 25 0 20 2 27 2 9 0 -5 1 30 1 77 0 77 0 87 -1 87 -2 0 -2 4 -2 31 0 28 0 31 2 30 1 -1 1 7 1 75 0 67 0 75 -1 74 -2 -1 -2 4 -2 42 l0 43 -5 11 -5 11 -16 14 c-15 14 -16 15 -26 18 l-10 4 -172 0 c-149 0 -171 0 -169 2 2 1 -13 1 -117 1 -104 0 -119 0 -117 -1 2 -2 -9 -2 -85 -2 -77 0 -87 0 -87 2 0 1 -7 1 -61 1 -54 0 -61 0 -61 -1z m836 -37 c11 -7 11 -18 0 -25 l-3 -2 -432 -1 c-467 0 -438 0 -444 6 -8 8 -4 21 7 24 2 0 165 1 436 1 l433 0 3 -3z m-436 -73 c9 -4 9 -4 13 -13 l3 -8 0 -51 0 -50 -3 -8 c-4 -10 -4 -10 -13 -14 l-8 -3 -31 0 -30 0 -8 3 c-10 4 -10 4 -14 14 l-3 8 0 50 0 51 3 8 c4 9 3 9 13 13 l8 3 31 0 31 0 8 -3z m-256 -58 l8 -3 3 -8 3 -9 0 -44 0 -44 -3 -9 -3 -8 -8 -3 -9 -3 -86 0 -87 0 -9 3 -8 3 -3 8 -3 9 0 44 0 44 3 9 3 8 8 3 8 3 87 0 87 0 9 -3z m682 0 l8 -3 3 -9 4 -9 0 -43 0 -43 -4 -9 -3 -9 -8 -3 -8 -3 -95 0 -94 0 -8 3 -8 3 -3 9 -4 9 0 43 0 43 4 9 3 9 8 3 8 3 94 0 95 0 8 -3z m-392 -174 l0 -17 -3 0 -2 0 -1 16 c0 18 0 19 3 19 2 0 3 -1 3 -18z m-385 -21 l156 -4 -164 0 c-178 0 -164 0 -164 6 0 3 -21 3 172 -2z m-238 -59 c0 -1 -6 -1 -15 -1 -9 0 -15 0 -15 1 0 1 6 1 15 1 9 0 15 0 15 -1z', 'M425 235 c-12 -2 -21 -4 -21 -4 -1 0 -2 -3 -4 -5 -5 -6 -5 -3 -2 -39 l1 -27 5 -5 6 -5 21 0 22 0 5 5 5 6 0 34 0 35 -6 4 c-7 5 -5 5 -32 1z M1551 224 c-1 -2 -16 -2 -289 -2 -235 0 -289 -1 -290 -2 -1 -1 -2 -6 -2 -18 0 -14 0 -17 -2 -17 -1 0 -2 -15 0 -18 2 -3 1 -3 289 -3 l284 0 0 3 c0 11 6 40 9 46 3 5 4 16 1 11z M1772 222 c0 -2 1 -6 3 -10 3 -5 9 -34 9 -45 l0 -3 71 0 c62 0 70 0 70 2 0 1 2 1 16 1 l17 0 1 -3 c1 -3 5 -4 16 -4 17 0 18 1 18 20 0 18 -2 20 -16 20 l-7 0 0 9 c0 10 -1 13 -4 13 -1 0 -44 0 -96 0 -91 0 -95 0 -97 2 -1 1 -1 1 -1 -2z', 'M1043 802 c-5 -3 -7 -11 -5 -19 l1 -3 61 0 61 0 1 3 c3 8 0 16 -5 19 -5 2 -110 1 -114 0z M1000 750 c-16 -5 -16 -30 1 -35 5 -1 868 -1 873 0 17 5 17 30 0 35 -5 1 -869 1 -874 0z M1326 712 c-1 -1 25 -1 74 -1 49 0 75 0 74 1 -1 1 -29 1 -74 1 -45 0 -73 0 -74 -1z M1358 675 c-10 -4 -9 -4 -13 -13 l-3 -8 0 -54 0 -53 3 -8 c4 -10 4 -10 14 -14 l8 -3 33 0 34 0 8 3 c9 4 9 4 13 14 l3 8 0 53 0 54 -3 8 c-4 9 -4 9 -13 13 l-8 3 -34 0 -34 0 -8 -3z m78 -12 c4 -2 6 -3 8 -8 l2 -5 0 -50 0 -49 -2 -6 c-2 -5 -4 -6 -8 -8 l-4 -2 -32 0 -31 0 -5 2 c-5 2 -6 3 -8 8 l-2 6 0 50 1 51 2 4 c5 10 63 15 79 7z M1368 542 l0 -5 32 0 32 0 0 5 0 4 -32 0 -32 0 0 -4z M1971 637 c-2 -3 -1 -148 1 -149 3 -2 6 1 6 5 0 2 0 3 1 4 1 0 1 2 1 4 0 3 0 4 2 4 0 0 1 1 1 2 0 0 -1 1 -1 1 -2 0 -2 7 -2 60 0 39 0 60 -1 61 -1 0 -1 1 -1 3 0 4 -4 8 -7 5z M989 617 l-8 -3 -3 -8 -3 -9 0 -47 0 -47 3 -9 3 -8 8 -3 9 -3 90 0 89 0 9 3 8 3 3 8 3 9 0 47 0 47 -3 9 -3 8 -8 3 -9 3 -90 0 -90 0 -8 -3z m189 -11 c10 -4 10 -5 10 -56 0 -65 13 -58 -101 -58 -113 0 -100 -7 -100 58 0 65 -13 58 100 58 l85 0 6 -2z M1028 499 l0 -5 60 0 59 0 0 5 0 4 -59 0 -60 0 0 -4z M1657 617 l-8 -3 -3 -9 -4 -9 0 -46 0 -46 4 -9 3 -9 8 -3 8 -3 97 0 98 0 8 3 8 3 3 9 4 9 0 46 0 46 -4 9 -3 9 -8 3 -8 3 -98 0 -97 0 -8 -3z m203 -11 c5 -2 6 -3 8 -8 l3 -6 0 -42 0 -41 -3 -7 c-4 -11 3 -10 -105 -10 -109 0 -102 -1 -106 10 l-3 7 0 41 0 42 3 6 c4 11 -3 10 105 10 92 0 93 0 98 -2z M1699 499 l0 -5 64 0 63 0 0 5 0 4 -63 0 -64 0 0 -4z M1464 460 c0 -1 0 -10 0 -21 l1 -19 5 0 6 0 0 20 0 21 -6 0 c-3 0 -5 0 -6 -1z M664 457 c-1 -1 -3 -2 -5 -2 -3 -1 -7 -6 -7 -10 0 -1 -1 -3 -2 -4 -2 -3 -2 -14 1 -12 1 1 1 0 1 -13 0 -16 1 -19 8 -21 6 -1 13 0 15 3 1 1 3 2 4 2 2 0 2 0 2 17 0 15 0 17 -1 16 -2 -1 -2 0 -2 7 0 8 -2 14 -5 14 -1 0 -1 0 0 1 0 1 1 2 1 2 0 2 -9 1 -10 0z M1970 350 c0 -51 0 -77 1 -77 1 0 1 -1 1 -2 0 -1 1 -1 3 -1 l3 1 0 21 c0 16 0 23 1 23 2 2 2 24 0 25 -1 0 -1 10 0 10 1 0 1 11 1 33 0 21 0 32 -1 32 -1 0 -1 1 -1 3 0 5 -3 9 -6 9 -2 0 -2 -4 -2 -77z M817 360 l0 -4 18 0 18 0 0 4 0 4 -18 0 -18 0 0 -4z M592 292 l-18 -3 -18 -9 -17 -9 -14 -14 -14 -13 -9 -18 -9 -17 -3 -20 -2 -19 2 -19 3 -19 9 -18 c8 -15 10 -19 16 -24 4 -4 8 -9 9 -11 12 -19 40 -36 64 -42 39 -8 86 10 107 42 1 2 5 7 9 11 9 9 24 37 25 48 l2 7 404 0 404 0 1 -7 c1 -11 16 -39 25 -48 4 -4 8 -9 9 -11 37 -57 134 -57 171 0 1 2 5 7 9 11 9 9 24 37 25 48 l2 7 70 0 71 0 0 11 0 11 -69 0 -69 0 0 3 c0 2 -1 12 -3 22 l-3 18 -8 17 -9 17 -14 13 -13 14 -18 9 -18 9 -19 3 -20 3 -19 -3 -19 -3 -18 -9 -17 -9 -14 -14 -14 -13 -9 -17 -8 -17 -3 -18 c-2 -10 -3 -20 -3 -22 l0 -3 -281 0 c-210 0 -282 0 -283 1 -4 2 -4 3 -4 10 l0 7 -23 0 -22 0 -2 -6 c-2 -4 -3 -5 -8 -7 l-5 -2 -86 0 -87 0 -2 19 -3 20 -9 17 -9 18 -14 13 -13 14 -18 9 -18 9 -19 3 c-11 2 -20 3 -21 3 -1 0 -9 -2 -19 -3z m30 -98 c9 -2 11 -2 18 -7 9 -6 9 -7 1 -4 -8 4 -12 4 -13 -1 -1 -3 -2 -9 -4 -15 -6 -21 -6 -21 18 -15 l16 4 0 4 c0 2 -1 7 -3 10 -2 7 -2 7 5 -3 30 -45 -30 -105 -75 -74 -9 6 -9 7 -1 4 8 -4 12 -4 13 1 1 3 2 9 4 15 6 21 6 21 -18 15 l-16 -4 0 -4 c0 -2 1 -7 3 -10 2 -7 2 -7 -5 3 -22 33 3 78 47 83 0 0 5 -1 10 -2z m1050 0 c9 -2 27 -11 26 -13 -1 0 -8 3 -16 7 -20 8 -19 8 -39 0 -18 -8 -18 -8 -8 -1 7 5 15 8 27 9 0 0 5 -1 10 -2z m-57 -34 c-8 -20 -8 -20 0 -40 4 -9 7 -16 6 -15 -16 17 -18 43 -5 63 3 4 5 8 6 8 0 0 -3 -7 -7 -16z m95 7 c12 -19 10 -45 -6 -62 -1 -1 2 6 6 15 5 11 6 17 6 20 0 3 -1 9 -6 20 -4 9 -7 16 -6 15 0 0 3 -4 6 -8z m-42 -16 c4 -2 7 -7 7 -11 0 -13 -16 -17 -23 -6 -6 10 6 23 16 17z m-24 -59 c19 -8 18 -8 38 0 18 8 18 8 8 1 -13 -9 -24 -10 -45 -5 -2 0 -6 2 -10 6 -5 3 -8 5 -7 5 1 -1 8 -4 16 -7z M595 188 c-18 -7 -18 -7 -2 -23 11 -11 19 -16 19 -12 0 1 2 8 4 16 8 28 5 30 -21 19z M568 166 c-16 -36 -15 -38 16 -30 l16 5 0 3 c0 3 -1 4 -12 15 -14 15 -17 15 -20 7z M641 144 l-15 -5 -1 -3 c0 -3 1 -4 12 -15 16 -17 16 -17 24 3 11 25 9 27 -20 20z M613 127 c0 -1 -2 -8 -4 -16 -8 -28 -5 -30 21 -19 19 7 18 7 2 23 -11 11 -19 16 -19 12z M403 281 c-5 -6 -2 -24 4 -24 5 0 6 3 5 14 -1 13 -3 15 -9 10z', 'M662 790 l0 -5 163 0 163 0 0 5 0 4 -163 0 -163 0 0 -4z M1650 790 l0 -5 113 0 112 0 0 5 0 4 -112 0 -113 0 0 -4z M1362 667 c-5 -2 -6 -4 -8 -8 l-2 -4 -1 -54 0 -53 2 -6 c2 -5 3 -6 8 -8 l5 -2 34 0 35 0 4 2 c4 2 6 3 8 8 l2 6 0 52 0 53 -2 5 c-2 5 -4 6 -8 8 l-4 3 -34 0 c-33 0 -34 0 -39 -2z m67 -125 c0 -2 -4 -2 -29 -2 -25 0 -29 0 -29 2 0 1 4 1 29 1 25 0 29 0 29 -1z M1978 563 c0 -45 0 -67 1 -66 1 0 1 23 1 66 0 42 0 65 -1 66 -1 0 -1 -22 -1 -66z M993 609 c-9 -4 -9 -5 -9 -59 0 -69 -13 -61 103 -61 117 0 104 -8 104 61 0 55 0 55 -10 59 l-6 2 -88 0 c-87 0 -89 0 -94 -2z m151 -110 c0 -2 -7 -2 -56 -2 -50 0 -57 0 -57 2 0 1 7 1 57 1 49 0 56 0 56 -1z M1661 609 c-4 -2 -5 -3 -7 -8 l-3 -6 0 -45 0 -44 3 -7 c4 -11 -3 -10 109 -10 111 0 104 -1 108 10 l3 7 0 44 0 45 -3 6 c-4 11 4 10 -109 10 -93 0 -96 0 -101 -2z m162 -110 c0 -2 -7 -2 -60 -2 -54 0 -61 0 -61 2 0 1 7 1 61 1 53 0 60 0 60 -1z M698 496 c-15 -18 -30 -35 -32 -37 l-3 -4 5 0 4 -1 32 37 c18 21 32 37 32 38 0 0 -2 0 -5 0 l-4 1 -29 -34z M750 511 c-2 -2 -14 -14 -38 -41 l-34 -38 0 -15 c0 -7 0 -15 -1 -15 0 -2 8 -2 92 -2 l92 0 4 5 5 5 0 46 0 47 -5 5 -6 5 -52 0 c-52 0 -53 0 -57 -2z M633 420 c-23 -27 -22 -25 -19 -27 3 -3 3 -3 22 19 l16 19 0 5 0 6 -19 -22z', 'M601 197 c-24 -4 -41 -22 -46 -46 l-2 -11 2 -11 c5 -24 22 -42 46 -46 l12 -3 11 3 c24 4 41 22 46 46 l2 11 -2 11 c-5 24 -22 42 -46 46 l-11 3 -12 -3z m14 -7 c1 0 2 -1 2 -3 0 -3 13 -8 14 -6 3 4 17 -3 20 -11 4 -8 5 -11 3 -11 -2 0 -3 1 1 -8 2 -5 3 -6 5 -6 4 0 4 -4 0 -15 -8 -20 -8 -18 -9 -17 -2 1 -2 0 -4 -3 -1 -3 -3 -4 -6 -5 -3 -1 -3 -1 -2 -3 2 -1 1 -2 -12 -7 -15 -6 -19 -7 -19 -3 0 4 -13 9 -14 7 -3 -4 -17 3 -20 11 -4 8 -5 11 -3 11 2 0 3 -1 -1 8 -2 5 -3 6 -5 6 -4 0 -4 4 0 15 8 20 8 18 9 17 2 -1 2 0 4 3 1 3 3 4 6 5 3 1 3 1 2 3 -2 1 -1 2 12 7 15 7 14 6 17 5z M606 151 c-9 -4 -7 -21 3 -23 9 -1 15 3 15 12 0 10 -8 15 -18 11z M1651 197 c-24 -4 -41 -22 -46 -46 l-2 -11 2 -11 c5 -24 22 -42 46 -46 l12 -3 11 3 c24 4 41 22 46 46 l2 11 -2 11 c-5 24 -22 42 -46 46 l-11 3 -12 -3z m29 -13 c21 -9 18 -5 26 -26 l8 -18 -8 -18 c-8 -21 -5 -17 -26 -26 -20 -8 -15 -8 -35 0 -21 9 -18 5 -26 26 l-8 18 8 18 c8 21 5 17 26 26 20 8 15 8 35 0z M1656 151 c-9 -4 -7 -21 3 -23 9 -1 15 3 15 12 0 10 -8 15 -18 11z', 'M613 173 c-2 -9 -4 -17 -5 -17 0 0 -5 5 -12 11 l-12 12 -3 -1 c-3 -1 -5 -2 -6 -5 l-2 -4 12 -13 c7 -6 12 -12 11 -12 0 0 -7 -2 -15 -4 -19 -5 -18 -4 -15 -13 l3 -7 16 5 c8 2 16 3 16 3 0 0 -2 -7 -4 -16 -2 -8 -4 -15 -3 -15 1 -1 13 -6 13 -6 1 0 3 8 5 16 2 9 4 17 5 17 0 0 5 -5 12 -11 l12 -12 3 1 c3 1 5 2 6 5 l2 4 -12 13 c-7 6 -12 12 -11 12 0 0 7 2 15 4 19 5 18 4 15 13 l-3 7 -16 -5 c-8 -2 -16 -3 -16 -3 0 1 5 20 8 29 0 2 -1 3 -5 4 -10 5 -9 6 -14 -12z m7 -28 c3 -5 1 -11 -5 -13 -4 -1 -9 1 -10 5 -4 9 9 15 15 8z M1659 156 c-5 -1 -8 -4 -11 -9 -7 -15 10 -30 24 -20 14 10 4 32 -13 29z m11 -11 c3 -5 1 -11 -5 -13 -4 -1 -9 1 -10 5 -4 9 9 15 15 8z', 'M912 420 c1 -3 1 -6 2 -7 0 -1 32 -1 188 -1 l188 0 0 3 c-1 1 -1 3 -1 3 -1 0 -373 8 -375 8 -2 0 -2 -1 -2 -6z M1510 416 c-2 -3 1 -5 9 -5 4 0 99 -2 210 -4 221 -4 232 -4 230 -3 -2 2 -447 14 -449 12z', 'M1336 825 c-13 -7 -16 -36 -3 -43 4 -3 230 -3 234 0 13 7 10 36 -3 43 l-6 3 -108 0 -107 0 -7 -3z M1319 709 l-8 -3 -3 -8 -3 -8 0 -220 0 -220 3 -8 3 -8 9 -3 9 -4 71 0 71 0 9 4 9 3 3 8 3 8 0 220 0 220 -3 8 -3 8 -9 3 -9 4 -72 0 -71 0 -9 -4z m160 -3 l7 -2 3 -8 3 -7 0 -219 0 -219 -3 -7 -3 -8 -8 -3 -7 -3 -71 0 -70 0 -8 3 -8 3 -3 7 -3 7 0 220 0 220 3 7 c3 7 3 7 9 9 l7 3 72 0 73 0 7 -3z M882 288 l0 -113 3 0 3 0 0 113 0 112 -3 0 -3 0 0 -112z M1977 277 c-1 -2 -2 -3 -3 -4 -2 0 -2 -1 -2 -10 l0 -9 3 0 3 0 0 13 c0 12 0 14 -1 10z', 'M1966 740 l0 -6 5 0 5 0 0 6 0 6 -5 0 -5 0 0 -6z M1977 412 c0 -5 0 -61 1 -62 3 -2 5 58 2 63 -1 3 -2 2 -3 -1z', 'M1977 337 c0 -5 0 -21 1 -22 3 -2 4 18 2 23 -1 3 -2 2 -3 -1z']
  };
  // The tilt is drawn larger than life. a: degrees clockwise, about px on the ground.
  var lvTurned = {}, lvRaf = 0;
  function lvArt(k, a, px, line) {
    return '<g data-van="' + k + '" data-a="' + a.toFixed(2) + '" data-x="' + px + '" transform="rotate(' + a.toFixed(2) + ' ' + px + ' 925)">' + (line ? '<path class="lvg" d="M' + line[0] + ' 907H' + line[1] + '"/>' : '') +
      '<g transform="matrix(1 0 0 -1 0 950)">' + LVP[k].map(function (d, i) { return d && '<path class="c' + i + '" d="' + d + '"/>'; }).join('') + '</g></g>';
  }
  function lvSvg(box, h, label) { return '<svg class="lvd" viewBox="' + box + '" role="img" aria-label="' + esc(label) + '">' + h + '</svg>'; }
  function lvLimit(a, most) { return Math.max(-most, Math.min(most, a)); }
  // deg: under 0 with the left side low, the opposite way to the sensor's.
  function lvRear(deg, flat, motor, label) { return lvSvg('100 -30 2100 1060', lvArt(motor ? 'mrear' : 'rear', flat ? 0 : lvLimit(deg * 9, 11), 1150, [650, 1650]), label); }
  function lvSide(deg, flat, motor, label) { return lvSvg(motor ? '10 -60 2340 1180' : '-80 -60 2340 1180', lvArt(motor ? 'mside' : 'side', flat ? 0 : lvLimit(deg * 9, motor ? 6 : 9), motor ? 1138 : 1375, motor ? [330, 2100] : [90, 2080]), label); }
  // to: 1 to raise, -1 to lower, 0 at the saved height, null with none saved.
  function lvHitch(deg, to, label) {
    var a = lvLimit(deg * 2, 5), y = Math.round(745 - 1315 * Math.sin(a * Math.PI / 180)), t = y - to * 155;
    return lvSvg('-150 20 2300 1030', lvArt('side', a, 1375) + (to === null ? '<path class="lvb" d="M-130 ' + (y + 155) + 'H60V' + (y + 100) + '"/><circle cx="60" cy="' + (y + 95) + '" r="27"/>' :
      '<path class="lva" d="M-125 ' + t + 'H125' + (to ? 'M-50 ' + (t + to * 130) + 'V' + (t + to * 32) + 'M-88 ' + (t + to * 70) + 'L-50 ' + (t + to * 32) + 'L-12 ' + (t + to * 70) : '') + '"/>'), label);
  }
  // Swings each drawing from where it was to its new tilt.
  function lvSwing() {
    lvRaf = 0;
    var all = root.querySelectorAll('[data-van]'), still = window.matchMedia && matchMedia('(prefers-reduced-motion:reduce)').matches, now = Date.now(), go = false, i;
    for (i = 0; i < all.length; i++) {
      var g = all[i], k = g.getAttribute('data-van'), to = +g.getAttribute('data-a'), o = lvTurned[k];
      if (!o || still) o = lvTurned[k] = { a: to, v: 0, t: now };
      var dt = Math.min(.033, (now - o.t) / 1000);
      o.v += ((to - o.a) * 60 - o.v * 13) * dt; o.a += o.v * dt; o.t = now;
      if (Math.abs(to - o.a) + Math.abs(o.v) < .02) { o.a = to; o.v = 0; } else go = true;
      g.setAttribute('transform', 'rotate(' + o.a.toFixed(2) + ' ' + g.getAttribute('data-x') + ' 925)');
    }
    if (go && !document.hidden) lvRaf = requestAnimationFrame(lvSwing);
  }
  // "25 mm" as a big figure and a small unit.
  function lvNum(v) { var p = v.split(' '); return '<b class="lvn">' + esc(p[0]) + (p[1] ? '<small>' + esc(p[1]) + '</small>' : '') + '</b>'; }
  function lvZone(art, label, v, side) { return '<section class="lvz">' + art + '<div class="lvr"><div><p>' + label + '</p>' + v + '</div><div class="lvs">' + side + '</div></div></section>'; }
  var LVWAIT = '<i class="lvw" aria-hidden="true"></i>';   // turns beside a title, so a wait never looks stuck
  function lvMsg(title, text, btn) { return '<section class="lvm"><h2>' + title + '</h2>' + (text ? '<p>' + text + '</p>' : '') + (btn || '') + '</section>'; }
  function lvBtn(act, label, cls) { return '<button class="b wide' + (cls === undefined ? ' acc' : cls) + '" data-act="lv" data-n="' + act + '">' + label + '</button>'; }
  function lvMessage() {
    var s = lv && lvFresh() ? lv.state : lvFail >= (lv ? 1 : 2) ? 'away' : 'connecting';
    lvSince = s === 'connecting' ? lvSince || Date.now() : 0;
    var slow = lv && lvSince && Date.now() - lvSince > 8000;   // it usually takes about 5 seconds
    return s === 'live' ? '' : s === 'connecting' ? lvMsg(LVWAIT + (slow ? 'Still connecting' : 'Connecting'), slow ? 'Close the Savvy app if it\'s open.' : 'This can take a few seconds.') :
      s === 'paused' ? lvMsg('Paused', 'Not used for 10 minutes.', lvBtn('wake', 'Carry on')) :
        s === 'off' ? lvMsg('No level sensor', 'An admin can add one in Settings, Extras.') :
          s === 'away' ? lvMsg('No reading', 'The unit isn\'t answering.') :
            lvMsg('No reading', 'The Savvy app may be using the sensor, or it has no power.', lvBtn('wake', 'Try again'));
  }
  function levelView() {
    var motor = !!(lv && lv.motor), tab = motor ? 'level' : lvTab, msg = lvMessage();
    var h = '<header class="lvh"><div class="hd"><h1>Level</h1></div><button class="orb" data-act="view" data-n="home" aria-label="Close">' + ic('close', 22) + '</button></header><main class="pg lv">';
    if (!motor) h += '<div class="seg">' + [['level', 'Level'], ['hitch', 'Hitch']].map(function (t) { return '<button class="' + (tab === t[0] ? 'sel' : '') + '" aria-pressed="' + (tab === t[0]) + '" data-act="lv" data-n="tab-' + t[0] + '">' + t[1] + '</button>'; }).join('') + '</div>';
    if (tab === 'hitch') return h + (msg || lvHitchView()) + lvSaved(!msg) + '</main>';
    if (msg) return h + msg + lvRain(false) + '</main>';
    var s = lv.side, f = lv.front, deg = function (x) { return x.by ? '<i>' + esc(x.deg) + '</i>' : ''; };
    var st = !s.lean ? 'Side to side' : s.lean === 'left' ? 'Leaning left' : 'Leaning right', ft = !f.nose ? 'Front to back' : f.nose === 'down' ? 'Nose down' : 'Nose up';
    return h + '<div class="lvzs">' + lvZone(lvRear(-lv.roll, !s.lean, motor, st), st, lvNum(s.lean ? s.by || s.deg : 'Level'), deg(s)) +
      lvZone(lvSide(lv.pitch, !f.nose, motor, ft), ft, lvNum(f.nose ? f.by || f.deg : 'Level'), deg(f)) + '</div>' + lvRain(true) + '</main>';
  }
  // The saved rain position: how the van sat when the roof drained well. Saving needs a reading, clearing doesn't.
  function lvRain(live) {
    var r = lv && lv.rain, off = level() < 2 ? ' disabled' : '', about = tip('Save how the van sits when rain runs off the roof well, so you can match it next time.');
    if (!r) return live ? '<section class="lvp"><div>' + ic('rain', 26) + '<p><b>Rain position</b>' + about + '</p><button class="b" data-act="lv" data-n="rain-save" aria-label="Save rain position"' + off + '>Save</button></div></section>' : '';
    var s = r.side, f = r.front, a = s.by || s.deg, b = f.by || f.deg, side = s.lean === 'left' ? 'Left ' + a : 'Right ' + a, nose = f.nose === 'down' ? 'down ' + b : 'up ' + b;
    var t = s.lean ? f.nose ? side + ', nose ' + nose : side : f.nose ? 'Nose ' + nose : 'Level';
    return '<section class="lvp"><div>' + ic('rain', 26) + '<p><b>Rain position</b>' + about + '<span class="at">' + esc(t) + '</span></p>' + (live && r.here ? '<em role="img" aria-label="Sitting at this position">' + ic('check', 24) + '</em>' : '') +
      '<button class="b" data-act="lv" data-n="rain-more" aria-label="Change rain position" aria-expanded="' + lvMore + '">' + ic('more', 22) + '</button></div>' +
      (lvMore ? '<div class="row"><button class="b" data-act="lv" data-n="rain-clear"' + off + '>Clear</button><button class="b" data-act="lv" data-n="rain-save"' + (live ? off : ' disabled') + '>Save new</button></div>' : '') + '</section>';
  }
  function lvHitchView() {
    var k = lv.hitch, t = !k ? (lv.units === 'in' ? 'Wind 4 in above the ball' : 'Wind 100 mm above the ball') : !k.do ? 'Check the ball is clear' : k.do === 'raise' ? 'Raise hitch' : 'Lower hitch';
    return '<section class="lvz big">' + lvHitch(lv.pitch, !k ? null : !k.do ? 0 : k.do === 'raise' ? 1 : -1, t) + '<div class="lvr"><div><p>' + t + '</p>' + (k ? lvNum(k.do ? k.by : 'Ready') : '') + '</div></div></section>';
  }
  // The saved height, and changing it. Saving needs a reading, clearing doesn't.
  function lvSaved(live) {
    var k = lv && lv.hitch, off = level() < 2 ? ' disabled' : '';
    if (!k) return live ? '<div class="lvf"><button class="b wide acc" data-act="lv" data-n="save"' + off + '>Save hitch height</button></div>' : '';
    var at = k.at ? new Date(k.at * 1000).toLocaleString([], { weekday: 'short', day: 'numeric', month: 'short', hour: 'numeric', minute: '2-digit' }) : '';
    return '<div class="lvf">' + (at ? '<p>Saved ' + esc(at) + '</p>' : '') + '<div class="row"><button class="b" data-act="lv" data-n="clear"' + off + '>Clear</button><button class="b" data-act="lv" data-n="save"' + (live ? off : ' disabled') + '>Save new</button></div></div>';
  }
  // Settings, Extras, Level sensor.
  function levelCard() {
    if (!find(/^level sensor$/i, 'text_sensor')) return '';
    if (!lv) return ldCard('<p class="mut wait">Loading...</p>');
    var s = lv.state === 'live' && !lvFresh() ? 'connecting' : lv.state, c = function (t, p, b) { return ldCard('<h3>' + ic('level', 20) + t + '</h3>' + (p ? '<p class="mut">' + p + '</p>' : '') + b); };
    if (s === 'finding') return c('Looking for the sensor' + LVWAIT, 'This can take 20 seconds.', lvBtn('cancel', 'Cancel', ''));
    if (s === 'nothing') return c('No sensor found', 'Close the Savvy app and check the sensor has power.', lvBtn('find', 'Try again') + lvBtn('cancel', 'Cancel', ''));
    if (lv.trial) {
      if (s === 'connecting') return c('Connecting' + LVWAIT, 'This can take a few seconds.', lvBtn('cancel', 'Cancel', ''));
      if (s !== 'live') return c('No reading', 'Close the Savvy app and check the sensor has power.', lvBtn('find', 'Try again') + lvBtn('cancel', 'Cancel', ''));
      var d = lv.front.deg, lo = lv.pitch < 0;
      return c('Is this your sensor?', lv.motor ? (lo ? 'Front is ' + esc(d) + ' low.' : 'Front is ' + esc(d) + ' high.') + ' Check that looks right.' :
        (lo ? 'Hitch is ' + esc(d) + ' low.' : 'Hitch is ' + esc(d) + ' high.') + ' Wind the jockey wheel and this should change.', lvBtn('use', 'Use this sensor') + lvBtn('no', 'Not mine', ''));
    }
    if (!lv.set) return c('SavvyLevel', 'Close the Savvy app first.', lvBtn('find', 'Find sensor'));
    var inch = lv.units === 'in';
    var box = function (key, label) {
      var v = lv[key] ? inch ? Math.round(lv[key] / 2.54) / 10 : lv[key] : '';
      return '<label class="lvi"><span>' + label + '</span><input data-lv="' + key + '" type="number" min="0" step="any" inputmode="decimal" value="' + v + '"><em>' + (inch ? 'in' : 'mm') + '</em></label>';
    };
    var ago = lv.ago === undefined ? '' : lv.ago < 60 ? 'Last read just now' : lv.ago < 3600 ? 'Last read ' + Math.round(lv.ago / 60) + ' min ago' : 'Last read over an hour ago';
    return ldCard('<p class="lab">Show sizes in</p><div class="seg">' + [['mm', 'mm'], ['in', 'Inches']].map(function (u) { return '<button class="' + (lv.units === u[0] ? 'sel' : '') + '" data-act="lv" data-n="units-' + u[0] + '">' + u[1] + '</button>'; }).join('') + '</div>' +
      box('width', 'Wheel to wheel') + box('length', lv.motor ? 'Front to back wheels' : 'Wheel to jockey wheel')) +
      ldCard('<h3>' + ic('level', 20) + 'SavvyLevel</h3>' + (ago ? '<p class="mut">' + ago + '</p>' : '') + lvBtn('remove', 'Remove sensor', ''));
  }
  // A size typed in Settings, in mm or inches. Empty clears it.
  function lvSize(t) {
    var v = t.value.trim(), n = v === '' ? 0 : Math.round(parseFloat(v) * (lv && lv.units === 'in' ? 25.4 : 1));
    if (!isFinite(n) || t.validity && t.validity.badInput) { say('That size doesn\'t look right.'); ldRedraw(); return; }
    lvAct(t.getAttribute('data-lv'), n, 'Saved.');
  }
  function lvClick(n) {
    if (/^tab-/.test(n)) { lvTab = n.slice(4); lvMore = false; window.scrollTo(0, 0); }
    else if (n === 'wake') { if (lv) lv.state = 'connecting'; lvSeq++; lvNew = true; loadLevel(); }
    else if (/^units-/.test(n)) lvAct('units', n.slice(6));
    else if (n === 'rain-more') { lvMore = !lvMore; ldRedraw(); }
    else if (n === 'rain-save') { if (!(lv && lv.rain) || confirm('Replace the saved rain position?')) { lvMore = false; lvAct('save', 'rain', 'Rain position saved.'); } }
    else if (n === 'rain-clear') { if (confirm('Clear the saved rain position?')) { lvMore = false; lvAct('clear', 'rain', 'Cleared.'); } }
    else if (n === 'save') { if (!(lv && lv.hitch) || confirm('Replace the saved hitch height?')) lvAct('save', undefined, 'Hitch height saved.'); }
    else if (n === 'clear') { if (confirm('Clear the saved hitch height?')) lvAct('clear', undefined, 'Cleared.'); }
    else if (n === 'remove') { if (confirm('Remove this sensor? Saved positions go too.')) lvAct('remove', undefined, 'Sensor removed.'); }
    else lvAct(n, undefined, n === 'use' ? 'Sensor saved.' : '');
  }
  function helpView() {
    var here = window.CARAVAN_HOST || location.host, vpn = txt(/^vpn ip$/i), ios = /iphone|ipad|ipod/i.test(navigator.userAgent);
    var steps = function (list) { return '<ol>' + list.map(function (x) { return '<li>' + x + '</li>'; }).join('') + '</ol>'; };
    var iosSteps = steps(['Open this page in <b>Safari</b>.', 'Tap the <b>Share</b> button (the square with an arrow).',
      'Scroll down and tap <b>Add to Home Screen</b>, then <b>Add</b>.']);
    var andSteps = steps(['Open this page in <b>Chrome</b>.', 'Tap the <b>three dots</b> menu at the top right.',
      'Tap <b>Add to Home screen</b> (or <b>Install app</b>), then <b>Add</b>.']);
    var h = '<header>' + back(isAdmin() ? 'settings/unit' : 'settings') + '<div class="hd"><h1>Help</h1></div></header><main class="two"><div class="scol">';
    h += '<section class="glass card"><h3>' + ic('star', 20) + 'Put it on your home screen</h3>' +
      '<p class="mut">It then opens full screen with its own icon.</p>' +
      '<p class="lab"><b>' + (ios ? 'iPhone and iPad (this device)' : 'iPhone and iPad') + '</b></p>' + iosSteps +
      '<p class="lab"><b>' + (!ios ? 'Android (this device)' : 'Android') + '</b></p>' + andSteps + '</section>';
    h += '<section class="glass card"><h3>' + ic('wifi', 20) + 'Which address to use</h3>' +
      '<p class="mut">The icon opens the address you added it from.</p>' +
      '<p><b>' + worded('In the {van} only:', 'Nearby only:') + '</b> <code translate="no">http://' + esc(here) + '</code> ' + worded('(this page now). Works on the {van}\'s Wi-Fi.', '(this page now). Works on the same Wi-Fi as the unit.') + '</p>' +
      '<p><b>' + worded('In the {van} and away, with Tailscale on your router:', 'Nearby and away, with Tailscale on your router:') + '</b> the same address works anywhere while the Tailscale app is on.</p>' +
      (vpn ? '<p><b>With Tailscale on this unit:</b> <code translate="no">http://' + esc(vpn) + '</code> works anywhere while the Tailscale app is on. Add the icon from that address.</p>'
        : '<p><b>With Tailscale on this unit:</b> use the unit\'s Tailscale address, ' + (isAdmin() ? 'shown in Settings, Connection, Tailscale once it is connected.' : 'which an admin can see in Settings, Connection, Tailscale.') + '</p>') +
      '<p class="mut">Start the address with <b>http://</b>, not https.</p></section>';
    h += '</div><div class="scol">';
    h += '<section class="glass card"><h3>' + ic('bt', 20) + 'Connection and the phone app</h3>' +
      '<p class="mut">The display talks to one device at a time: this unit or the RedVision app. ' +
      '<b>Always on</b> suits a kiosk tablet, or Home Assistant and dashboard data 24/7. The RedVision app can\'t connect. ' +
      '<b>Connect when in use</b> suits you if you still use the RedVision app sometimes. It connects while the page or app is open, and checks every few minutes for Home Assistant. ' +
      '<b>Off</b> leaves the display to the RedVision app.</p>' +
      '<p class="mut">Switches only work while connected. On Connect when in use, the RedVision app can connect about 2 minutes after you close the page and app.</p></section>';
    h += '<section class="glass card"><h3>' + ic('list', 20) + 'Switches and names</h3>' +
      '<p class="mut">' + worded('Names come from RedVision. Change them in Settings, Your {van}, Switches and template. Circuits RedVision runs itself aren\'t listed.',
        'Names come from RedVision. Change them in Settings, Your setup, Switches and template. Circuits RedVision runs itself aren\'t listed.') + ' <b>Option</b> marks circuits that aren\'t always fitted.</p></section>';
    h += '<section class="glass card"><h3>' + ic('lock', 20) + 'Access and passwords</h3>' +
      '<p class="mut">Settings need the admin password.</p>' +
      '<p class="mut">If you forget the admin password, use a backup code. ' +
      'If the codes are lost too, hold the unit\'s button for 10 seconds to clear all passwords and kiosks.</p></section>';
    h += '<section class="glass card"><h3>' + ic('gear', 20) + 'More help</h3>' +
      '<p class="mut">More guides: github.com/shanelord01/caravan-openarc-esphome</p></section>';
    return h + '</div></main>';
  }

  /* ------------------------------------------------------------- settings */
  // An "i" beside a label, with the detail in a tooltip: under the pointer, or on a tap. t: a line, or several.
  var tipOpen = '';
  function tip(t) {
    var a = [].concat(t).filter(Boolean), id = a.join('|'), on = tipOpen === id;
    return '<button class="tip" data-act="tip" data-n="' + esc(id) + '" aria-label="More about this" aria-expanded="' + on + '">' + ic('info', 18) + '</button><span class="tipb' + (on ? ' on' : '') + '" role="tooltip">' + a.map(function (x) { return '<i>' + esc(x) + '</i>'; }).join('') + '</span>';
  }
  function back(to) { return '<button class="orb" data-act="view" data-n="' + esc(to) + '" aria-label="Back">' + ic('back', 22) + '</button>'; }
  // Firmware updates: the unit checks this project's releases every 12 hours.
  function updInfo() {
    var u = find(/^firmware$/i, 'update'), st = u ? String(u.state || '').toUpperCase() : '';
    return { e: u, ready: st === 'UPDATE AVAILABLE', busy: st === 'INSTALLING', latest: u ? String(u.value || '') : '', cur: u && u.cur };
  }
  // What the last update did, from the unit's "Last Update": "1.10.01 installed automatically
  // 2027-01-11 02:14" or "1.10.01 undone 2027-01-11 02:31: it could not join the Wi-Fi".
  function lastUpdate() {
    var m = /^(\S+) (installed automatically|installed|undone)(?: (\d{4})-(\d\d)-(\d\d) (\d\d):(\d\d))?(?:: (.*))?$/.exec(txt(/^last update$/i) || '');
    if (!m) return null;
    // The unit's own local time, shown as it is: this device may be in another timezone.
    var at = m[3] ? new Date(+m[3], m[4] - 1, +m[5], +m[6], +m[7]).toLocaleString([], { dateStyle: 'medium', timeStyle: 'short' }) : '';
    return { v: m[1], how: m[2], at: at, why: m[8] || '' };
  }
  function wentBack(v, why, cur) {
    v = esc(v); cur = esc(cur || '');
    var end = cur ? 'so the unit went back to ' + cur + '.' : 'so the unit went back to the version before.';
    if (/download/.test(why)) return v === 'unknown' ? 'The file wasn\'t for this unit, so it wasn\'t installed.' : 'The download wasn\'t version ' + v + ' for this unit, so it wasn\'t installed.';
    if (/first minute/.test(why)) return /power/.test(why) ? 'The power was cut while version ' + v + ' was starting, ' + end : 'Version ' + v + ' stopped just after it started, ' + end;
    if (/crashing/.test(why)) return 'Version ' + v + ' kept crashing, ' + end;
    if (/Wi-Fi/.test(why)) return 'Version ' + v + ' couldn\'t connect to your Wi-Fi, ' + end;
    if (/display/.test(why)) return 'Version ' + v + ' couldn\'t connect to your display, ' + end;
    return 'Version ' + v + ' couldn\'t restore remote access, ' + end;
  }
  // Not in the live stream, so that apps don't list it as a switch: read while its row shows.
  var autoAt = 0, autoSet = 0;   // when it was last read, and last changed here
  function loadAutoUpd() {
    var at = autoAt = Date.now();
    return fetch('/switch/Install%20Updates%20Automatically', { cache: 'no-store' }).then(function (r) { return r.ok ? r.json() : null; })
      .then(function (j) { if (j && at > autoSet) { onState(j); schedule(); } }).catch(function () {});   // not an answer from before the change
  }
  function setAutoUpd(name, on) {
    post('switch', name, on ? 'turn_on' : 'turn_off').then(function () {
      autoAt = autoSet = Date.now();
      onState({ id: 'switch/' + name, value: on, state: on ? 'ON' : 'OFF' }); schedule();
      setTimeout(loadAutoUpd, 1000);   // and what the unit made of it
    }).catch(function () {});
  }
  function autoUpdRow() {
    if (Date.now() - autoAt > 10000) loadAutoUpd();
    var e = find(/^install updates automatically$/i, 'switch');
    if (!e) return '';
    var tze = find(/^timezone$/i, 'text');
    // Overnight needs the unit's timezone: it takes this browser's if it has none.
    if (isOn(e) && tze && !tze.state && !tzTried && isAdmin()) { tzTried = true; setTimeout(function () { setTz().catch(function () {}); }, 0); }
    return diagRow('Install updates automatically', isOn(e) ? 'On' : 'Off', 'Overnight, 3 days after a release. Waits if you\'re using the page, app or switches.',
      'autoupd', isOn(e) ? 'Turn off' : 'Turn on') + (isOn(e) ? tzRow() : '');
  }
  function updateCard() {
    var up = updInfo(), lu = lastUpdate(), undone = lu && lu.how === 'undone';
    if (!up.e) return '';
    var h = '<section class="glass card' + (up.ready ? ' hi' : '') + '"><h3>' + ic('star', 20) + 'Software</h3>';
    if (up.busy) return h + '<p class="warnt">Updating. The unit restarts in a minute or two. Leave it plugged in.</p></section>';
    if (undone) h += '<p class="warnt">' + wentBack(lu.v, lu.why, up.cur) + '</p>';
    var when = lu && lu.at ? '<p class="mut">' + (undone ? (/download/.test(lu.why) ? 'Refused ' : 'Went back ') : lu.how === 'installed' ? 'Installed ' : 'Installed automatically ') + esc(lu.at) + '.</p>' : '';
    if (up.ready) {
      h += when + '<p>Version <b>' + esc(up.latest) + '</b> is ready' + (up.cur ? ' (you have ' + esc(up.cur) + ')' : '') + '.</p>' +
        (up.e.sum ? '<p class="mut">' + esc(up.e.sum) + '</p>' : '') +
        (up.e.url ? '<p class="mut">What\'s new: ' + esc(up.e.url) + '</p>' : '') +
        '<button class="b wide acc" data-act="upd">Install update</button>' +
        '<p class="mut">Takes a minute or two. Switches and settings stay as they are.</p>';
    } else {
      h += '<p class="mut">' + (up.cur ? 'Version ' + esc(up.cur) + '. ' : '') + 'Up to date. Checks twice a day.</p>' + when +
        '<button class="b wide" data-act="updcheck">Check now</button>';
    }
    return h + autoUpdRow() + '</section>';
  }
  function settings() {
    if (!isAdmin()) return settingsLimited();
    if (own(SUBS, spage)) {
      var sb = SUBS[spage];
      return '<header>' + back('settings/' + sb[0]) + '<div class="hd"><h1>' + (spage === 'load' ? esc(itemTitle()) : sb[2]) + '</h1></div></header><main class="pg">' +
        (sb[3](spage) || '<p class="mut">Not on this unit, or still loading.</p>') + '</main>';
    }
    var pg = SPAGES.filter(function (p) { return p[0] === spage; })[0];
    if (!pg) return settingsList();
    var h = '<header>' + back('settings') + '<div class="hd"><h1>' + esc(spageName(pg)) + '</h1></div></header><main class="pg">';
    if (spage === 'van') {
      if (!tpls) loadTemplates();
      var ctpl = curTpl().name, f = txt(/active faults/i) || 'None', bad = !/^none$/i.test(f);
      var fs = fittedSel();
      h += undoNote() + (fs ? '<section class="glass card">' + fs + '</section>' : '') + rows('', navRow('view', 'customise', 'list', 'Switches and template',
        { t: newerTpl() ? 'Newer template available' : !ctpl ? 'No template chosen yet' : ctpl === 'None' ? 'Names from RedVision' : ctpl + ' template' }) +
        subRows(['loads']) +
        '<div class="srow">' + ic('shield', 22) + '<div><b>Faults</b><span' + (bad ? ' class="w"' : '') + '>' + esc(f) + '</span></div></div>') +
        rows('RedVision settings', subRows(['master', 'battery', 'charger', 'night', 'storage']));
    } else if (spage === 'extras') {
      h += rows('', subRows(['aircon', 'level'])) || '<p class="mut">Not on this unit, or still loading.</p>';
    } else if (spage === 'display') {
      h += rows('', subRows(['look'])) + rows('Screen on the unit', subRows(['bright', 'pages', 'chip'])) +
        rows('RedVision display', subRows(['bluetooth', 'pairing']));
    } else if (spage === 'net') {
      h += (reconnectCard() + rows('', subRows(['wifi', 'phones', 'tailscale']))) || '<p class="mut">This unit has no network settings to change.</p>';
    } else if (spage === 'access') {
      h += accessCard() + haCard();
    } else if (spage === 'unit') {
      h += restartCard() + updateCard() + rows('', subRows(['diag']) +
        navRow('view', 'help', 'star', 'Help and tips', { t: 'Home screen, addresses and more' }) +
        navRow('wizagain', '', 'check', 'Run setup again', { t: 'Pairing, switches and passwords' }));
    }
    return h + '</main>';
  }
  // A list of rows, with a heading over it. Nothing when this unit has none of them.
  function rows(title, h) { return h ? (title ? '<h2>' + title + '</h2>' : '') + '<div class="glass list snav">' + h + '</div>' : ''; }
  function subRows(ks) {
    return ks.map(function (k) { var t = rowNote(k); return t ? navRow('view', 'settings/' + k, SUBS[k][1], SUBS[k][2], t) : ''; }).join('');
  }
  // The line under a row, from its parts. Each part is its own piece of text, so each is translated.
  function parts(a, own) {
    a = a.filter(Boolean);
    if (!a.length) return { t: 'Not read yet' };
    return { h: a.map(function (x) { return '<i' + (own ? ' translate="no"' : '') + '>' + esc(x) + '</i>'; }).join(own ? ', ' : ' \u00b7 ') };
  }
  // What a row's settings are set to now: {t} text or {h} HTML, with w set when it needs attention.
  // Null when this unit doesn't have them.
  function rowNote(k) {
    var card = ADV.filter(function (c) { return c[0] === k; })[0], e;
    if (card) {
      var has = card[2].filter(function (x) { return advNow(x) !== null; });
      if (!has.length) return null;
      if (advChanged(card).length) return { t: 'Changes not applied yet', w: 1 };
      var v = function (d, n) { return advNow([d, n]) || ''; }, a;
      if (k === 'battery') a = [v('select', 'Battery Type'), v('number', 'Battery Capacity') && v('number', 'Battery Capacity') + ' Ah'];
      else if (k === 'charger') a = [v('select', 'System Mode'), v('number', 'AC Current Limit') && 'AC limit ' + v('number', 'AC Current Limit') + ' A'];
      else if (k === 'night') a = [v('select', 'Night Mode'), v('select', 'Night Mode') === 'On' && v('time', 'Night Mode Start') && v('time', 'Night Mode End') && clock(v('time', 'Night Mode Start')) + ' - ' + clock(v('time', 'Night Mode End'))];
      else a = [v('switch', 'Storage Profile')];
      return a.some(Boolean) ? parts(a) : { t: k === 'night' ? 'Not set yet' : 'Not read yet' };
    }
    if (k === 'loads') {
      var nl = Object.keys(learnedLoads()).length;
      if (!nl && !find(/^show load split$/i, 'switch')) return null;
      var ls = find(/^show load split$/i, 'switch');
      return parts([ls && !isOn(ls) && 'Hidden', nl ? nl + (nl > 1 ? ' switches learned' : ' switch learned') : 'Nothing learned yet']);
    }
    if (k === 'master') return masterNow() ? { t: masterLook().shown ? masterNow() : 'Hidden' } : null;
    if (k === 'aircon') return acCard() ? { t: isOn(find(/^air conditioner control$/i, 'switch')) ? 'Shown' : 'Hidden' } : null;
    if (k === 'level') return find(/^level sensor$/i, 'text_sensor') ? { t: levelSet() ? 'SavvyLevel' : 'Not set up' } : null;
    if (k === 'look') {
      var th = find(/^page theme$/i, 'select'), md = find(/^page mode$/i, 'select');
      return th || md || find(/^page title$/i, 'text') ? parts([th && th.state, md && md.state]) : null;
    }
    if (k === 'bright') {
      e = find(/^screen brightness$/i, 'number');
      if (!e) return null;
      var off = find(/^screen off after$/i, 'select'), o = off && off.state;
      return parts([isFinite(parseFloat(e.value)) && parseFloat(e.value) + '%', o && (o === 'Never' ? 'Screen always on' : 'Off after ' + o)]);
    }
    if (k === 'pages') {
      var ps = ['charging', 'tanks', 'connections', 'address'].map(function (p) { return find(new RegExp('^screen ' + p + ' page$', 'i'), 'switch'); }).filter(Boolean);
      var hid = ps.filter(function (p) { return !isOn(p); }).length;
      return ps.length ? { t: hid ? hid + ' hidden' : 'All shown' } : null;
    }
    if (k === 'chip') {
      var ro = find(/^screen rotation$/i, 'select'), ch = find(/^screen chip$/i, 'select');
      return ro || ch ? parts([ro && ro.state, ch && ch.state]) : null;
    }
    if (k === 'bluetooth') { e = find(/connection$/i, 'select'); return parts([txt(/link status/i) || 'Status unknown', e && e.state]); }
    if (k === 'pairing') {
      if (isOn(find(/pairing required/i, 'binary_sensor'))) return { t: 'The display is asking for a pairing code', w: 1 };
      e = find(/display mac/i, 'text');
      return { t: !e ? 'Pair with the display' : e.state ? 'Display saved' : 'Not paired yet' };
    }
    if (k === 'wifi') {
      if (!find(/^wi-fi 1 name$/i, 'text')) return null;
      var nets = [1, 2, 3].map(function (i) { var w = find(new RegExp('^wi-fi ' + i + ' name$', 'i'), 'text'); return w && w.state; }).filter(Boolean);
      return nets.length ? parts(nets, true) : { t: 'No networks saved' };
    }
    if (k === 'phones') {
      freshPair();
      if (!pair) return null;
      var n = (pair.phones || []).length;
      if ((pair.pending || []).length) return { t: 'A phone wants to pair', w: 1 };
      return { t: pair.code ? 'Waiting for a phone to pair' : n ? n + (n > 1 ? ' phones paired' : ' phone paired') : 'No phones paired' };
    }
    if (k === 'tailscale') {
      if (!find(/vpn auth key override/i, 'text')) return null;
      var hint = txt(/vpn setup hint/i);
      e = find(/^vpn enabled$/i, 'switch');
      return { t: e && !isOn(e) ? 'Off' : noVpnKey() ? 'Not set up' : isOn(find(/^vpn connected$/i, 'binary_sensor')) ? 'Connected' : /^$|no auth key|tailcat only/i.test(hint) ? 'Not set up' : /paused/i.test(hint) ? 'Paused' : 'Not connected' };
    }
    if (k === 'diag') return diagNote() || { t: 'Logs, crash report and restarts' };
    return null;
  }
  // A time such as 20:00 the way this device writes it.
  function clock(t) { var p = t.split(':'); return new Date(2000, 0, 1, +p[0], +p[1]).toLocaleTimeString([], { hour: 'numeric', minute: '2-digit' }); }
  // Crashes or an extra record left on. Null when there is nothing to say.
  function diagNote() {
    var n = crash && crash.on ? (crash.crashes || []).length : 0;
    if (n) return { t: n + (n > 1 ? ' crashes' : ' crash') + ' recorded', w: 1 };
    return isOn(find(/^vpn detailed log$/i, 'switch')) ? { t: 'VPN detailed log is on' } : null;
  }
  // note: {t} text or {h} HTML, with w set for a warning.
  function navRow(act, n, icon, name, note) {
    return '<button class="srow" data-act="' + act + '" data-n="' + n + '">' + ic(icon, 22) + '<div><b>' + name + '</b>' +
      '<span' + (note.w ? ' class="w"' : '') + '>' + (note.h || esc(note.t || '')) + '</span></div>' + ic('next', 20) + '</button>';
  }
  function restartCard() {
    if (!find(/^restart$/i, 'button')) return '';
    return '<section class="glass card"><h3>' + ic('refresh', 20) + 'Restart</h3><p class="mut">The page is back in about 30 seconds.</p>' +
      '<button class="b wide" data-act="restart">Restart the unit</button></section>';
  }
  function haCard() {
    if (!find(/^add to home assistant$/i, 'button')) return '';
    return '<section class="glass card"><h3>' + ic('plug', 20) + 'Home Assistant</h3><p class="mut">Restarts the unit, then gives you an hour to add it in Home Assistant.</p>' +
      '<button class="b wide" data-act="haadd">Add to Home Assistant</button></section>';
  }
  // RedVision settings: battery, charger, night mode and storage. Changes wait on the page until Apply, which
  // lists them and asks first. Each: key in SUBS, note, rows of [domain, name, label, step].
  var ADV = [
    ['battery', 'Changing the type or capacity makes the battery recalibrate.', [
      ['select', 'Battery Type', 'Type'], ['number', 'Battery Capacity', 'Capacity', 5],
      ['number', 'Battery Current Limit', 'Current limit', 1], ['number', 'Low SOC Alarm', 'Low SOC alarm', 1],
      ['number', 'Low Voltage Alarm', 'Low voltage alarm', 0.1]]],
    ['charger', '', [
      ['select', 'System Mode', 'System mode'], ['select', 'Vehicle Ignition Input', 'Vehicle ignition input'],
      ['number', 'Vehicle Current Limit', 'Vehicle current limit', 1], ['number', 'AC Current Limit', 'AC current limit', 0.5]]],
    ['night', 'Turns the electrical system fan off between these times. Charging may slow.', [
      ['select', 'Night Mode', 'Night mode'], ['time', 'Night Mode Start', 'Start'], ['time', 'Night Mode End', 'End']]],
    ['storage', 'Lowers the AC limit and turns off every output not ticked. Off puts both back.', [
      ['switch', 'Storage Profile', 'Storage profile'], ['number', 'Storage AC Limit', 'Storage AC limit', 0.5], ['keep', 'Storage Keep On', 'Stay on in storage']]]];
  var ADV_RECAL = /^battery (type|capacity)$/i;
  var ADV_NOREAD = /^(vehicle current limit|ac current limit|night mode( start| end)?)$/i;
  // The value a row shows now, as text: '' when not known.
  function keepKeys(s) { return String(s || '').split(/[\s,;]+/).filter(function (k) { return /^\d+\.\d+$/.test(k); }).sort().join(' '); }
  function keepOuts() {   // outputs that can stay on in storage: the ones shown on the home page
    return allSwitches().filter(function (x) { return x.key && x.shown && !/^all lights$/i.test(x.cfg); });
  }
  function advNow(r) {
    var e = ents[(r[0] === 'keep' ? 'text' : r[0]) + '/' + r[1]];
    if (!e) return null;
    if (r[0] === 'keep') return keepKeys(e.state);
    if (r[0] === 'number') { var nv = parseFloat(e.value); return isFinite(nv) ? String(+nv.toFixed(2)) : ''; }   // the unit sends numbers as text
    if (r[0] === 'switch') return isOn(e) ? 'On' : 'Off';
    // A time is known once night mode has been set here: its card sends all three together.
    if (r[0] === 'time') return /^\d\d:\d\d/.test(e.state || '') && advNow(['select', 'Night Mode']) ? e.state.slice(0, 5) : '';
    return e.state || '';
  }
  // The circuits RedVision keeps on by itself, which Storage mode also turns off.
  function modeDetails() {
    var c = find(/^logic circuits$/i, 'text_sensor'), lab = labels(), rows = [];
    String(c && c.state || '').split(/\s+/).forEach(function (p) {
      var m = /^(\d+\.\d+)=(\d)\/(\d+)$/.exec(p);
      if (m) rows.push('<li>' + esc(lab[m[1]] || m[1]) + ': ' + (m[2] === '1' ? 'on' : 'off') + '</li>');
    });
    return '<details class="mut"><summary>What Storage mode turns off</summary><p>Every output, and the always-on circuits below.</p>' +
      (rows.length ? '<p class="lab">Always-on circuits, current state</p><ul>' + rows.join('') + '</ul>' : '') + '</details>';
  }
  function advVal(r) { var k = r[0] + '/' + r[1]; return adv[k] !== undefined ? adv[k] : advNow(r); }
  // The charge the time left counts down to. The unit keeps it: nothing on the display changes.
  function cutoffCard() {
    var e = find(/^battery cutoff$/i, 'number');
    if (!e) return '';
    var cur = typeof e.value === 'number' ? e.value : parseFloat(e.state), l = [];
    for (var v = 0; v <= 90; v += 5) l.push(v);
    if (isFinite(cur) && l.indexOf(cur) < 0) l.push(cur);   // set to something between from Home Assistant
    l.sort(function (a, b) { return a - b; });
    return '<h2>Time left</h2><section class="glass card"><p class="lab">Count down to ' + tip(['Starts at 20% for lithium and 50% for other types.', 'If your system turns things off at a higher charge, set the same here.']) + '</p><select class="wide" aria-label="Count down to" data-act="numsel" data-n="' + esc(e.name) + '">' +
      (isFinite(cur) ? '' : '<option value="">Not read yet</option>') +
      l.map(function (v) { return '<option value="' + v + '"' + (v === cur ? ' selected' : '') + '>' + v + '%</option>'; }).join('') + '</select></section><h2>RedVision</h2>';
  }
  function advCard(k) {
    var h = k === 'battery' ? cutoffCard() : '';
    ADV.filter(function (c) { return c[0] === k; }).forEach(function (c) {
      var rows = c[2].filter(function (r) { return advNow(r) !== null; });
      if (!rows.length) return;
      h += '<section class="glass card">' + (c[1] ? '<p class="mut">' + c[1] + '</p>' : '');
      rows.forEach(function (r) {
        var k = r[0] + '/' + r[1], v = advVal(r), e = ents[(r[0] === 'keep' ? 'text' : r[0]) + '/' + r[1]] || {}, uom = e.uom ? ' (' + esc(e.uom) + ')' : '';
        if (r[0] === 'keep') {
          var on = ' ' + v + ' ';
          h += '<p class="lab">' + r[2] + '</p><div class="keepl">' + keepOuts().map(function (x) {
            return '<button class="' + (on.indexOf(' ' + x.key + ' ') >= 0 ? 'sel' : '') + '" data-act="advkeep" data-k="' + esc(x.key) + '">' + esc(x.name) + '</button>';
          }).join('') + '</div>';
        } else if (r[0] === 'switch') {
          h += '<p class="lab">' + r[2] + '</p><div class="seg">' + ['On', 'Off'].map(function (o) {
            return '<button class="' + (v === o ? 'sel' : '') + '" data-act="advsw" data-n="' + esc(k) + '" data-v="' + o + '">' + o + '</button>';
          }).join('') + '</div>';
        } else if (r[0] === 'select') {
          h += (r[1] === 'System Mode' ? modeDetails() : '') + '<label>' + r[2] + '<select data-adv="' + esc(k) + '">' + (v ? '' : '<option value="">' + (ADV_NOREAD.test(r[1]) ? 'Not set yet' : 'Not read yet') + '</option>') +
            (opts[r[1]] || []).map(function (o) { return '<option value="' + esc(o) + '"' + (o === v ? ' selected' : '') + '>' + esc(o) + '</option>'; }).join('') + '</select></label>';
        } else {
          h += '<label>' + r[2] + uom + '<input data-adv="' + esc(k) + '" ' + (r[0] === 'time' ? 'type="time"' :
            'type="number" inputmode="decimal" step="' + r[3] + '"') + ' placeholder="Not set yet" value="' + esc(v) + '"></label>';
        }
      });
      if (rows.some(function (r) { return ADV_NOREAD.test(r[1]); }))
        h += '<p class="mut">The system doesn\'t report ' + (c[0] === 'night' ? 'these' : 'these limits') + '. They show the last value set here.</p>';
      h += '<button class="b wide" data-act="advapply" data-n="' + c[0] + '">Apply</button></section>';
    });
    return h;
  }
  // RedVision's Master Switch: "On", "Off", "Partly off", or '' when the unit hasn't heard it.
  function masterNow() { return txt(/^master power$/i); }
  var masterWait = null;   // the master power just asked for, until the system reports it: {want, t}
  var MASTER = '@master';  // "ask" for master power: no switch has this name
  var masterWarn = '', masterYes = false;   // the warning is open, from the "save" button, the "cust" list or a "phone", and is it ticked
  var masterOk = false, masterPhone = null;   // the warning has been accepted since the page opened; the phone it is open for
  function masterCard() {
    var now = masterNow();
    if (!now) return '';
    var on = masterLook().shown;
    var h = '<section class="glass card"><p>Master power: <b>' + esc(now) + '</b> ' + tip(['The same as the power button on the display. Off turns off every output on it, and locks them until it is on again.', 'To allow it in the app, go to Connection, Openarc Remote.']) + '</p>';
    if (on) h += '<p class="mut">' + MASTER_RISK + '</p>';
    if (!isAdmin() || !find(/^page layout 1$/i, 'text')) return h + '</section>';
    return h + '<button class="b wide" data-act="mastershow" data-n="' + (on ? 'off">Hide from the home page' : 'on">Show on the home page') + '</button></section>' + masterSheet();
  }
  var MASTER_RISK = 'If your router or Openarc unit is on the Master Switch, off cuts your connection. Then only the display can turn it back on.';
  // When it is made visible, or a phone is allowed before that has been accepted.
  function masterSheet() {
    if (!masterWarn) return '';
    var ph = masterWarn === 'phone';
    return '<div class="scrim" data-act="masterno"></div><div class="glass sheet"><p>' + (ph ? 'Allow master power on this phone?' : 'Show master power on the home page?') + '</p>' +
      (ph ? '<p class="mut">It can then turn off everything on the Master Switch, which can include the fridge, from anywhere.</p>' : '') +
      '<p class="mut">' + MASTER_RISK + '</p>' +
      '<button class="b wide" role="checkbox" aria-checked="' + masterYes + '" data-act="masteryes"><span class="tick' + (masterYes ? ' on' : '') + '">' + (masterYes ? '&#10003;' : '') + '</span>I understand</button>' +
      '<div class="row"><button class="b" data-act="masterno">Cancel</button><button class="b acc" data-act="masterok"' + (masterYes ? '' : ' disabled') + '>' + (ph ? 'Allow' : 'Show') + '</button></div></div>';
  }
  function masterSave(show) {
    var lay = layout(), l = lay.master || {}, parts = [];
    Object.keys(lay).forEach(function (k) {
      var x = lay[k];
      if (k !== 'master') parts.push(layPart(k, x.n || '', x.i || '', x.s === undefined ? '' : x.s ? 1 : 0, x.o, x.p || '', x.d));
    });
    if (show || l.n || l.i) parts.push(layPart('master', l.n || '', l.i || '', show ? 1 : ''));
    writeLayout(parts).then(function () { setUndo(null); say(show ? 'Master power is on the home page.' : 'Master power is no longer on the home page.'); }, function (e) {
      say(e && e.message === 'full' ? 'Too many changes to save. Reset a few names and try again.' : 'Could not save. Check the connection to the unit.');
    });
  }
  function masterTile() {
    var now = masterNow(), m = masterLook();
    if (!now || !m.shown) return '';
    return '<button class="glass tile sw' + (now === 'On' ? ' on' : '') + (masterWait ? ' busy' : '') + '" data-act="master"><span class="bub">' + ic(m.icon, 22) + '</span><span class="nm">' + esc(m.name) + '</span>' +
      '<small>' + (masterWait ? (masterWait.want === 'On' ? 'Turning on' : 'Turning off') : now) + ' <span class="asks" title="Asks before turning off">' + ic('guard', 11) + '</span></small></button>';
  }
  // Sends it once. Never sent again by itself: no report means a message only.
  function masterSend(want) {
    if (masterWait) return;
    if (!linkOk()) { say('Not connected to the display yet. Tap Connect now.'); return; }
    var w = masterWait = { want: want === 'on' ? 'On' : 'Off', at: Date.now() };
    w.t = setTimeout(function () { masterDone(w, masterNow() === w.want ? '' : 'The system has not reported the change. Check the display.'); }, 15000);
    // A fresh ticket each time, and none after 5 seconds, so a press held up on a slow link can't switch it later.
    fetch('/auth/state', { cache: 'no-store' }).then(function (r) { return r.json(); }).then(function (j) {
      if (masterWait !== w) return;
      if (Date.now() - w.at > 5000) throw new Error('That took too long. Try again.');
      return authPost('/auth/master', 'do=' + want + '&ticket=' + encodeURIComponent(j.ticket || ''));
    }).catch(function (e) { masterDone(w, e.message); loadAuth(); });
    schedule();
  }
  function masterDone(w, m) {
    if (masterWait !== w) return;
    clearTimeout(w.t); masterWait = null;
    if (m) say(m); else schedule();
  }
  // The rows of a card changed on this page and not applied yet.
  function advChanged(c) {
    return c[2].filter(function (r) { var k = r[0] + '/' + r[1]; return adv[k] !== undefined && adv[k] !== advNow(r) && (adv[k] !== '' || r[0] === 'keep'); });
  }
  function advApply(card) {
    var c = ADV.filter(function (x) { return x[0] === card; })[0];
    if (!c) return;
    var ch = advChanged(c);
    var filled = [];   // values added here that nobody changed, dropped again if this stops short
    if (!ch.length) { say('Nothing has changed.'); return; }
    if (card === 'storage' && adv['switch/Storage Profile'] === 'On' && !advNow(['number', 'AC Current Limit'])) {
      say('Set the AC current limit under Charger first.'); return;
    }
    if (card === 'night') {   // sent together, so the page always knows all three
      ch = c[2].filter(function (r) { return advNow(r) !== null; });
      if (ch.some(function (r) { return !advVal(r); })) { say('Set night mode and both times first.'); return; }
      ch.forEach(function (r) { var k = r[0] + '/' + r[1]; if (adv[k] === undefined) { adv[k] = advNow(r); filled.push(k); } });
    }
    function drop() { filled.forEach(function (k) { delete adv[k]; }); }
    if (!linkOk()) { drop(); say('Connect to the display first.'); return; }
    if (card === 'storage' && adv['switch/Storage Profile'] !== undefined && Object.keys(locked()).length) { drop(); say('Turn master power on first.'); return; }
    if (card === 'storage' && String(adv['keep/Storage Keep On'] || '').length > 255) { say('Too many outputs ticked to stay on.'); return; }
    var names = {};
    keepOuts().forEach(function (x) { names[x.key] = x.name; });
    function keepList(s) { return s ? s.split(' ').map(function (k) { return names[k] || k; }).join(', ') : 'none'; }
    var msg = 'Change these RedVision settings?\n\n' + ch.map(function (r) {
      if (r[0] === 'keep') return r[2] + ': ' + keepList(adv['keep/' + r[1]]);
      var e = ents[r[0] + '/' + r[1]] || {}, u = r[0] === 'number' && e.uom ? ' ' + e.uom : '';
      return r[2] + ': ' + (advNow(r) || 'not set') + (advNow(r) ? u : '') + ' to ' + adv[r[0] + '/' + r[1]] + u;
    }).join('\n');
    if (ch.some(function (r) { return ADV_RECAL.test(r[1]); }))
      msg += '\n\nThe battery monitor will reset its charge reading and show Calibrating until the battery is next fully charged.';
    if (ch.some(function (r) { return r[1] === 'System Mode' && adv['select/System Mode'] === 'Storage'; }))
      msg += '\n\nStorage mode is for parking for weeks. It turns every output off, fridge included. Touring does not turn them back on.';
    if (!confirm(msg)) { drop(); return; }
    // Switches last, so the storage profile goes on with its new keep-on list and limit.
    ch = ch.filter(function (r) { return r[0] !== 'switch'; }).concat(ch.filter(function (r) { return r[0] === 'switch'; }));
    var p = Promise.resolve();
    ch.forEach(function (r) {
      var k = r[0] + '/' + r[1], v = adv[k];
      p = p.then(function () {
        if (r[0] === 'switch') return post('switch', r[1], v === 'On' ? 'turn_on' : 'turn_off');
        if (r[0] === 'select') return post('select', r[1], 'set', '?option=' + encodeURIComponent(v));
        if (r[0] === 'time') return post('time', r[1], 'set', '?value=' + encodeURIComponent(v + ':00'));
        if (r[0] === 'keep') return post('text', r[1], 'set', '?value=' + encodeURIComponent(v));
        return post('number', r[1], 'set', '?value=' + encodeURIComponent(v));
      }).then(function () { delete adv[k]; });
    });
    p.then(function () { say('Sent. Each value updates once the system accepts it.'); schedule(); }).catch(function () { drop(); schedule(); });
  }
  // The Settings front page: one row for each page, with what needs attention on it.
  function settingsList() {
    var h = '<header>' + back('home') + '<div class="hd"><h1>Settings</h1></div></header><main class="pg">';
    var up = updInfo();
    if (up.ready || up.busy) h += updateCard();
    if (auth && (!auth.set || auth.recovered || codes)) h += accessCard();
    h += '<div class="glass list snav">';
    SPAGES.forEach(function (p) {
      var sub = spageNote(p[0]);
      if (sub === null) return;
      h += navRow('view', 'settings/' + p[0], p[1], spageName(p), sub);
    });
    return h + '</div></main>';
  }
  // The line under a page's name on the front page: {t, w}, what needs attention (with w set) or
  // what is on the page. Null for a page this unit doesn't have.
  function spageNote(p) {
    if (p === 'van') {
      var f = txt(/active faults/i);
      if (f && !/^none$/i.test(f)) return { t: 'Faults: ' + f, w: 1 };
      if (find(/^battery type$/i, 'select') && calibrating()) return { t: 'Battery calibrating', w: 1 };
      if (isOn(find(/^storage profile$/i, 'switch'))) return { t: 'Storage profile on' };
      return { t: find(/^battery type$/i, 'select') ? 'Switches, battery, charger and storage' : 'Switches and template' };
    }
    if (p === 'extras') {
      var ex = [acCard() && 'Air conditioner', find(/^level sensor$/i, 'text_sensor') && 'Level sensor'].filter(Boolean);
      return ex.length ? parts(ex) : null;
    }
    if (p === 'display') {
      if (isOn(find(/pairing required/i, 'binary_sensor'))) return { t: 'The display is asking for a pairing code', w: 1 };
      return { t: find(/^screen brightness$/i, 'number') ? 'Colours, screen and RedVision display' : 'Colours and RedVision display' };
    }
    if (p === 'net') {
      var ven = find(/^vpn enabled$/i, 'switch');
      if (find(/vpn auth key override/i, 'text') && !noVpnKey() && !(ven && !isOn(ven)) && !isOn(find(/^vpn connected$/i, 'binary_sensor')) && !/^$|no auth key|tailcat only/i.test(txt(/vpn setup hint/i)))
        return { t: 'Remote access not connected' };
      if (find(/vpn auth key override/i, 'text')) return { t: 'Wi-Fi, remote access and reconnect' };
      return find(/^wi-fi 1 name$/i, 'text') ? { t: 'Wi-Fi networks' } : null;
    }
    if (p === 'access') {
      if (auth && (!auth.set || auth.recovered)) return { t: 'Set an admin password', w: 1 };
      return { t: find(/^add to home assistant$/i, 'button') ? 'Passwords, kiosks and Home Assistant' : 'Passwords and kiosks' };
    }
    var up = updInfo(), dn = diagNote();
    if (up.ready) return { t: 'Version ' + up.latest + ' is ready to install', w: 1 };
    if (dn) return dn;
    return { t: 'Restart, updates, help and diagnostics' };
  }
  function btCard() {
    var mode = find(/connection$/i, 'select');
    var h = '<section class="glass card"><p class="mut">Status: ' + esc(txt(/link status/i) || 'unknown') + '</p>';
    if (mode) {
      h += '<p class="lab">Connect to the display ' + tip(['The display talks to one device at a time.', 'Always on: for a kiosk tablet or Home Assistant. The RedVision app can\'t connect.', 'Connect when in use: if you still use the RedVision app sometimes.', 'Off: leaves the display to the RedVision app.']) + '</p><select class="wide" aria-label="Connect to the display" data-act="sel" data-n="' + esc(mode.name) + '">';
      (opts[mode.name] || [mode.state]).forEach(function (o) {
        h += '<option value="' + esc(o) + '"' + (o === mode.state ? ' selected' : '') + '>' + esc(o) + '</option>';
      });
      h += '</select>';
    }
    return h + '<button class="b wide" data-act="checknow">Connect now</button></section>';
  }
  function pairCard() {
    var found = txt(/display found/i), mac = find(/display mac/i, 'text');
    var needPair = isOn(find(/pairing required/i, 'binary_sensor'));
    return '<section class="glass card">' +
      '<p class="mut">Only needed once. On the display, open Settings, Bluetooth.</p>' +
      '<p class="mut">Display seen nearby: ' + esc(found || 'none yet') + '</p>' +
      (mac ? '<p class="mut">Paired display: ' + esc(mac.state || 'none') + '</p>' : '') +
      (needPair ? '<p class="warnt">The display is asking for a pairing code.</p>' : '') +
      '<ol class="mut"><li>Tap Pair now.</li><li>Type the code on the display. It sends on the sixth digit.</li></ol>' +
      '<div class="row"><button class="b" data-act="pair">Pair now</button>' +
      '<input id="code" inputmode="numeric" maxlength="6" placeholder="123456" value="' + esc(codeVal) + '"></div>' +
      (found && mac && !mac.state ? '<button class="b wide" data-act="usefound">Use the display seen nearby</button>' : '') + '</section>';
  }
  // Diagnostics: any crashes, the log, the two extra records (off unless chasing a problem), and
  // why the unit last started.
  function diagRow(name, state, note, act, btn) {
    return '<div class="acr" role="group" aria-label="' + name + '"><div><b>' + name + '</b>' + (state ? '<span>' + state + '</span>' : '') + '<span>' + note + '</span></div>' +
      '<button class="b sm" data-act="' + act + '"' + (act === 'view' ? ' data-n="logs"' : '') + '>' + btn + '</button></div>';
  }
  function diagCard() {
    var vl = find(/^vpn detailed log$/i, 'switch'), cs = crash && crash.on ? crash.crashes || [] : [], rs = crash ? crash.restarts || [] : [];
    var h = '<section class="glass card">';
    cs.forEach(function (c) {
      h += '<p class="warnt">The unit crashed' + (c.when ? ' around ' + esc(new Date(c.when * 1000).toLocaleString()) : '') + '.</p>' +
        '<pre class="crash" translate="no">' + esc(c.text) + '</pre>';
    });
    if (cs.length) h += '<p class="mut">Copy them, then paste into a new issue on the project\'s GitHub page.</p>';
    h += diagRow('Logs', '', 'What the unit is doing right now.', 'view', 'View logs');
    if (crash) h += diagRow('Crash report', crash.on ? 'On' : 'Off', crash.on && !cs.length ? 'No crash since it was turned on or cleared.' : 'Keeps the last 3 crashes.',
      crash.on ? 'crashoff' : 'crashon', crash.on ? 'Turn off' : 'Turn on');
    if (vl) h += diagRow('VPN detailed log', isOn(vl) ? 'On' : 'Off', 'Adds each step of remote access to the logs.', 'vpnlog', isOn(vl) ? 'Turn off' : 'Turn on');
    if (crash || vl) h += '<p class="mut">' + (crash && vl ? 'Leave both off unless you are chasing a problem.' : 'Leave it off unless you are chasing a problem.') + '</p>';
    if (rs.length) {
      h += '<div class="acr"><b>Why the unit started, newest first</b></div>';
      rs.forEach(function (r) { h += '<p class="mut">' + esc(restartLine(r, crash.on ? 'above' : '')) + '</p>'; });
    }
    if (crash && crash.on) h += '<div class="row"><button class="b" data-act="crashcopy">Copy</button><button class="b" data-act="crashclear">Clear</button></div>';
    return h + '</section>';
  }
  // Copies text. Browsers only allow the clipboard API on https, so on the unit's plain http page
  // it copies through a hidden text box instead.
  function copyText(t) {
    if (navigator.clipboard && window.isSecureContext) return navigator.clipboard.writeText(t);
    var ta = document.createElement('textarea'), ok = false;
    ta.value = t;
    ta.setAttribute('readonly', '');
    ta.style.cssText = 'position:fixed;top:0;left:0;opacity:0';
    document.body.appendChild(ta);
    ta.select();
    ta.setSelectionRange(0, t.length);
    try { ok = document.execCommand('copy'); } catch (e) { ok = false; }
    document.body.removeChild(ta);
    return ok ? Promise.resolve() : Promise.reject();
  }
  // One restart in words: when, why, and how long the unit had run before it.
  // at: where its crash is shown, above or below.
  function restartLine(r, at) {
    var t = r.when ? new Date(r.when * 1000).toLocaleString() : 'Time not known';
    return t + ': ' + r.why + (r.ran >= 0 ? ', after running ' + ranText(r.ran) : '') +
      (r.free >= 0 ? '. Memory then: ' + r.free + ' KB free, largest block ' + r.big + ' KB' : '') + (r.crash && at ? ' (crash ' + at + ')' : '');
  }
  function ranText(s) {
    if (s < 60) return s + 's';
    if (s < 3600) return Math.floor(s / 60) + 'm';
    if (s < 86400) return Math.floor(s / 3600) + 'h ' + Math.floor(s / 60) % 60 + 'm';
    return Math.floor(s / 86400) + 'd ' + Math.floor(s / 3600) % 24 + 'h';
  }
  function crashText() {
    var t = 'Restarts (' + (crash.board || '') + '):\n' + (crash.restarts || []).map(function (r) { return restartLine(r, 'below'); }).join('\n');
    (crash.crashes || []).forEach(function (c) {
      t += '\n\nCrash' + (c.when ? ' around ' + new Date(c.when * 1000).toISOString() : '') + ':\n' + c.text;
    });
    return t;
  }
  // Settings for kiosks, signed-in users and guests: colours, light or dark, and admin sign-in.
  function settingsLimited() {
    var h = '<header>' + back('home') + '<div class="hd"><h1>Settings</h1></div></header><main class="two"><div class="scol">' + lookCard(false);
    h += '</div><div class="scol"><section class="glass card"><h3>' + ic('lock', 20) + 'Admin</h3>';
    if (auth && auth.role === 'kiosk')
      h += '<p class="mut">This device is a kiosk' + (auth.name ? ': ' + esc(auth.name) : '') + '. Other settings need an admin.</p>';
    else
      h += '<p class="mut">Other settings need the admin password.' +
        (auth && auth.signed_in && auth.role === 'admin' ? ' Your admin sign-in timed out.' : '') + '</p>' +
        '<input id="adm" type="password" autocomplete="current-password" placeholder="Admin password or backup code" value="' + esc(edit.adm || '') + '">' +
        '<button class="b wide acc" data-act="adminin">Sign in as admin</button>';
    h += '</section><button class="b wide" data-act="view" data-n="help">' + ic('star', 18) + ' Help and tips</button>';
    if (auth && auth.signed_in && auth.role !== 'kiosk') h += '<button class="b wide" data-act="signout">Sign out</button>';
    return h + '</div></main>';
  }
  function lookCard(admin) {
    var th = find(/^page theme$/i, 'select'), md = find(/^page mode$/i, 'select'), t = admin ? find(/^page title$/i, 'text') : null;
    if (!th && !md && !t) return '';
    var cur = th && th.state ? String(th.state).toLowerCase() : 'autumn';
    var h = '<section class="glass card">' + (admin ? '' : '<h3>' + ic('palette', 20) + 'Appearance</h3>');
    if (t) h += '<label>Title<div class="row"><input id="ttl" maxlength="32" value="' + esc(edit.ttl !== undefined ? edit.ttl : (t.state || defTitle())) + '">' +
      '<button class="b" data-act="ttlsave">Save</button></div></label>';
    if (th) {
      h += '<p class="lab">Colours</p><div class="sw4">';
      Object.keys(THEMES).forEach(function (k) {
        h += '<button class="swatch s-' + k + (k === cur ? ' sel' : '') + '" data-act="theme" data-n="' + THEMES[k] + '"><i></i>' + THEMES[k] + '</button>';
      });
      h += '</div>';
    }
    if (md) {
      var m = String(md.state || 'System');
      h += '<p class="lab">Light or dark</p><div class="seg">';
      ['System', 'Light', 'Dark'].forEach(function (o) {
        h += '<button class="' + (o.toLowerCase() === m.toLowerCase() ? 'sel' : '') + '" data-act="tone" data-n="' + o + '">' + o + '</button>';
      });
      h += '</div><p class="mut">System follows your phone or computer.</p>';
    }
    var codes = Object.keys(LANGS);
    if (codes.length) {
      // The English word stays beside the translation, so someone who picked a language they cannot read finds the way back.
      h += '<p class="lab">' + 'Language' + (dict ? ' <span translate="no">(Language)</span>' : '') + '</p><div class="seg wrap">';
      [['', 'Automatic'], ['en', 'English']].concat(codes.map(function (c) { return [c, LANGS[c]['@name'] || c]; })).forEach(function (o, i) {
        h += '<button class="' + (o[0] === langPick ? 'sel' : '') + '" data-act="lang" data-n="' + esc(o[0]) + '"' + (i > 1 ? ' translate="no"' : '') + '>' + esc(o[1]) + '</button>';
      });
      h += '</div><p class="mut">Automatic follows your phone or computer. Set on this device only.</p>';
    }
    return h + '</section>';
  }

  /* ------------------------------------------------------ customise page */
  function custView() {
    var sw = allSwitches(), map = chanMap(), lab = labels(), lay = layout();
    if (!cust && Object.keys(map).length) {
      cust = {};
      var gk = groupKeys();
      sw.forEach(function (x) { if (x.key) cust[x.key] = { n: x.name, i: x.icon, s: x.shown, auto: x.auto, ai: guess(x.auto), cfg: x.cfg, fixed: x.fixed,
        uo: !!optionalNow[x.key], o: !!(lay[x.key] && lay[x.key].o), d: x.dim, g: gk.indexOf(x.key) >= 0 }; });
      for (var k in ents) {
        var e = ents[k];
        if (e.domain === 'sensor' && map[e.name] && e.uom === '%') {
          var lk = look(e.name, map, lab, lay);
          cust[lk.key] = { n: lk.name, i: '', s: lk.shown, auto: lk.auto, ai: '', cfg: e.name, tank: true, uo: !!optionalNow[lk.key], o: !!(lay[lk.key] && lay[lk.key].o) };
        }
      }
      if (masterNow() || lay.master) {
        var ml = masterLook(lay);
        cust.master = { n: ml.name, i: ml.icon, s: ml.shown, auto: 'Master power', ai: 'power', cfg: '', uo: true };
      }
      custTanks = tankList().map(function (t) { return t.key; }).filter(function (k) { return cust[k]; });
      Object.keys(cust).forEach(function (k) { if (cust[k].tank && custTanks.indexOf(k) < 0) custTanks.push(k); });   // hidden tanks go last
      custMoved = false;
      custBase = custSig();
    }
    var h = '<header>' + back('settings/van') + '<div class="hd"><h1>Switches</h1></div>' +
      '<button class="b sm acc" data-act="custsave">Save</button></header><main>' + tplSection() +
      '<h2>Your switches</h2><p class="mut">Rename them, change icons, or hide some.</p>' +
      (find(/^all lights group$/i, 'text') ? '<p class="mut">' + ic('group', 14) + ' adds a light to All Lights.</p>' : '') +
      (find(/^dimmable lights$/i, 'text') ? '<p class="mut">' + ic('dim', 14) + ' is for lights that dim. ' + tip('The icon then switches the light, and the tile opens the brightness slider.') + '</p>' : '');
    var keys = cust ? Object.keys(cust).filter(function (k) { return !cust[k].tank; }).concat(custTanks) : [];
    var hasGroup = !!find(/^all lights group$/i, 'text');
    if (!keys.length) h += '<p class="mut">Waiting for the switch list from the unit...</p><div>';
    keys.forEach(function (k, ki) {
      var c = cust[k], ti = custTanks.indexOf(k);
      if (ti === 0) h += (ki ? '</div>' : '') + '<h2>Water tanks</h2><p class="mut">The arrows set their order on the home page.</p><div class="glass list">';
      else if (ki === 0) h += '<div class="glass list">';
      h += '<div class="ci' + (c.s ? '' : ' off') + '">' +
        (c.tank ? '<span class="bub">' + ic(/grey|black/i.test(c.n + c.cfg) ? 'grey' : 'water', 20) + '</span>' :
          '<button class="bub pk" data-act="pick" data-n="' + esc(k) + '" aria-label="Choose icon">' + ic(c.i, 20) + '</button>') +
        '<input data-key="' + esc(k) + '" maxlength="24" value="' + esc(c.n) + '" placeholder="' + esc(c.auto) + '">' +
        (slotTag(c.cfg) ? '<span class="fx" title="' + esc(c.cfg) + '">' + esc(slotTag(c.cfg)) + '</span>' : '') +
        (c.fixed || k === 'master' ? '' : c.uo ? '<span class="fx" title="Not always fitted. Show it if you have it">Option</span>' :
          '<button class="fx tg' + (c.o ? ' sel' : '') + '" data-act="opttog" data-n="' + esc(k) + '" aria-pressed="' + !!c.o + '" title="' +
          (c.o ? 'Not always fitted, so templates hide it. Tap to clear' : 'Tap if some of this model don\'t have it') + '">Option</button>') +
        (c.fixed ? '<span class="fx" title="RedVision holds this circuit on or off itself, so switching it here does nothing">Fixed</span>' : '') +
        (c.tank ? '<span class="mv"><button data-act="tmove" data-n="' + esc(k) + '" data-d="-1" aria-label="Move up"' + (ti === 0 ? ' disabled' : '') + '>' + ic('up', 18) + '</button>' +
          '<button data-act="tmove" data-n="' + esc(k) + '" data-d="1" aria-label="Move down"' + (ti === custTanks.length - 1 ? ' disabled' : '') + '>' + ic('down', 18) + '</button></span>' : '') +
        (!c.tank && canDim(c.cfg) ? '<button class="orb sm' + (c.d ? ' sel' : '') + '" data-act="dimtog" data-n="' + esc(k) + '" aria-pressed="' + !!c.d + '" title="' +
          (c.d ? 'Dimmable: its tile opens a brightness slider. Tap to turn off' : 'Tap if this light dims') + '" aria-label="Dimmable">' + ic('dim', 18) + '</button>' : '') +
        (!c.tank && hasGroup && k !== 'master' ? '<button class="orb sm' + (c.g ? ' sel' : '') + '" data-act="grptog" data-n="' + esc(k) + '" aria-pressed="' + !!c.g + '" title="' +
          (c.g ? 'In All Lights. Tap to leave it out' : 'Tap to add it to All Lights') + '" aria-label="In All Lights">' + ic('group', 18) + '</button>' : '') +
        '<button class="orb sm" data-act="vis" data-n="' + esc(k) + '" aria-label="' + (c.s ? 'Hide' : 'Show') + '">' + ic(c.s ? 'eye' : 'eyeoff', 18) + '</button></div>';
    });
    h += '</div><div class="row"><button class="b" data-act="custreset">Reset all</button>' +
      '<button class="b" data-act="readnames">Read names from RedVision</button></div>' +
      '<section class="glass card"><h3>' + ic('bolt', 20) + '<span>Template files</span>' + tip(['Save makes a template of your setup to share. It includes your title and names.', 'Load applies one someone sent you.']) + '</h3>' + tplFiles() + '</section>';
    if (pickFor && cust[pickFor]) {
      h += '<div class="scrim" data-act="pickclose"></div><div class="glass sheet"><p>Icon for ' + esc(cust[pickFor].n) + '</p><div class="icons">';
      PICK.forEach(function (n) {
        h += '<button class="bub' + (cust[pickFor].i === n ? ' sel' : '') + '" data-act="icon" data-n="' + n + '">' + ic(n, 22) + '</button>';
      });
      h += '</div><button class="b wide" data-act="pickclose">Done</button></div>';
    }
    return h + masterSheet() + '</main>';
  }
  // Unsaved changes on Customise switches, which a template file would leave out.
  function unsavedNote() { return custDirty() ? 'Your unsaved changes to the switches below will be lost.\n\n' : ''; }
  function custDirty() { return !!cust && custSig() !== custBase; }
  function custSig() { return custParts().join('|') + '#' + grpList(); }
  // The lights All Lights switches, as chosen here: "48.16 48.17 ...".
  // Group keys for outputs not on this page (a module that hadn't reported) stay in.
  function grpKeysCust() {
    var c = cust || {}, ks = groupKeys().filter(function (k) { return !c[k]; });
    Object.keys(c).forEach(function (k) { if (c[k].g && !c[k].tank) ks.push(k); });
    return ks.sort();
  }
  function grpList() { return keyList(grpKeysCust()); }
  // Outputs can be marked dimmable, once the firmware keeps the list of dimmable lights. The
  // TVMS1280's outputs are relays, which don't dim.
  function canDim(cfg) { return /^module \d+ output \d+$/i.test(cfg || '') && slotType(cfg) !== 'Prime' && !!find(/^dimmable lights$/i, 'text'); }
  function dimKeys() { return keyList(Object.keys(cust || {}).filter(function (k) { return cust[k].d && !cust[k].tank; }).sort()); }
  function saveCust() {
    var t = find(/^dimmable lights$/i, 'text'), dk = dimKeys(), restart = !!t && String(t.state || '') !== dk;
    var gl = grpList(), grp = !!find(/^all lights group$/i, 'text') && groupKeys().sort().join(' ') !== gl;
    if (gl.split(' ').filter(Boolean).length < grpKeysCust().length) { say('All Lights has too many lights to save. Take some out.'); return; }
    writeCust(custParts(), restart || grp ? function () {
      return (grp ? setText(/^all lights group$/i, gl) : Promise.resolve()).then(function () { return restart && setText(/^dimmable lights$/i, dk); });
    } : null, restart);
  }
  function custParts() {
    var parts = [], lay = layout();
    Object.keys(cust).forEach(function (k) {
      var c = cust[k], n = String(c.n || '').replace(/[~|]/g, '').trim();
      var nm = n && n !== c.auto ? n : '', icn = c.tank || c.i === c.ai ? '' : c.i;
      var opt = !!c.o;                       // marked as an option here or by a template
      var dflt = !(c.fixed || c.uo || c.o);  // always-on circuits and van options start hidden
      var pos = !c.tank || custMoved === 'clear' ? '' : custMoved ? custTanks.indexOf(k) + 1 : lay[k] && lay[k].p || '';
      var dm = !c.tank && !!c.d;
      if (nm || icn || c.s !== dflt || opt || pos || dm) parts.push(k + '~' + nm + '~' + icn + '~' + (c.s === dflt ? '' : c.s ? 1 : 0) + '~' + (opt ? 'o' : '') + (pos || dm ? '~' + (pos || '') : '') + (dm ? '~d' : ''));
    });
    return cust.master ? parts : parts.concat(masterPart(lay));
  }
  function writeCust(parts, then, restart) {
    writeLayout(parts).then(function () { return then && then(); }).then(function () {
      cust = null; setUndo(null); say(restart ? 'Saved. The unit restarts to apply the dimming change.' : 'Saved.');
      location.hash = 'settings/van'; view = viewFromHash(); },
      function (e) {
        say(e && e.message === 'full' ? 'Too many changes to save. Reset a few names and try again.' :
          e && e.message === 'none' ? 'This firmware has no place to keep page settings.' : 'Could not save. Check the connection to the unit.');
      });
  }

  function wifiCard() {
    if (!find(/^wi-fi 1 name$/i, 'text')) return '';
    var h = '<section class="glass card"><p class="mut">It joins the first one it finds, from the top. ' + tip('The setup network is always last. If none is in range, it starts an "Openarc Setup" hotspot.') + '</p>';
    for (var i = 1; i <= 3; i++) {
      var ne = find(new RegExp('^wi-fi ' + i + ' name$', 'i'), 'text'), saved = ne && ne.state;
      var nv = edit['wn' + i] !== undefined ? edit['wn' + i] : (saved || '');
      var pv = edit['wp' + i] || '';
      h += '<div class="wf"><span class="wn">' + i + '</span><div>' +
        '<input id="wn' + i + '" autocomplete="off" autocapitalize="off" placeholder="Network name" value="' + esc(nv) + '">' +
        '<input id="wp' + i + '" type="password" autocomplete="new-password" placeholder="' + (saved ? 'Password (leave blank to keep)' : 'Password') + '" value="' + esc(pv) + '">' +
        '</div></div>';
    }
    return h + '<p class="mut">Back in about a minute.</p>' +
      '<button class="b wide" data-act="wifisave">Save and restart</button></section>';
  }
  // Drops the remote access link and makes it again, for Tailscale and Openarc Remote both.
  function reconnectCard() {
    if (!find(/vpn reconnect/i, 'button')) return '';
    var en = find(/^vpn enabled$/i, 'switch'), off = en && !isOn(en), none = /no auth key/i.test(txt(/vpn setup hint/i));
    return '<section class="glass card"><h3>' + ic('refresh', 20) + 'Reconnect</h3><p class="mut">' +
      (off ? 'Remote access is off. Turn it on under Tailscale below.' : none ? 'Nothing to reconnect yet. Add a key under Tailscale below.' : 'If a phone can\'t reach the unit from away.') + '</p>' +
      '<button class="b wide" data-act="vpnreconnect"' + (off || none ? ' disabled' : '') + '>Reconnect remote access</button></section>';
  }
  // No Tailscale key. "VPN Connected" then only means the relay for Openarc Remote is up.
  function noVpnKey() { return txt(/vpn auth key source/i) === 'Not set'; }
  // The question to ask before saving a key that Tailscale would not take from a device, '' if it looks
  // right (https://tailscale.com/docs/reference/key-prefixes, and Headscale's own two formats).
  function keyDoubt(v) {
    if (/^tskey-api-/.test(v)) return 'This is a Tailscale API access token, not an auth key. The unit can\'t connect with it. Save it anyway?';
    if (/^tskey-client-/.test(v)) return 'This is a Tailscale OAuth client secret, not an auth key. The unit can\'t connect with it. Save it anyway?';
    if (/^tskey-(?!scim-|webhook-)\S{12,}$|^hskey-auth-\S+$|^[0-9a-f]{48}$/.test(v)) return '';
    return 'This doesn\'t look like a Tailscale auth key, which starts with tskey-auth-. Save it anyway?';
  }
  function vpnCard() {
    var key = find(/vpn auth key override/i, 'text');
    if (!key) return '';
    var on = isOn(find(/^vpn connected$/i, 'binary_sensor')), en = find(/^vpn enabled$/i, 'switch');
    var ip = txt(/^vpn ip$/i), hint = txt(/vpn setup hint/i), src = txt(/vpn auth key source/i);
    // The unit gives the time the key was saved here as "Added 2026-12-17 19:09".
    var added = /^Added (\d{4})-(\d\d)-(\d\d)/.exec(src);
    var none = noVpnKey();
    src = added ? 'Key added ' + when(new Date(+added[1], added[2] - 1, +added[3]) / 1000) : src && !none ? 'Auth key: ' + src : '';
    return '<section class="glass card">' +
      '<p class="mut">Reach this page from anywhere on your Tailscale network. ' + tip('Make an auth key in the Tailscale admin console (Settings, Keys) and paste it here.') + '</p>' +
      '<p class="mut">Status: ' + (none ? 'Not set up' : on ? 'Connected' + (ip ? ', ' + esc(ip) : '') : esc((hint || 'Not set up').replace(/ in Settings, Connection, Tailscale on the unit's page/i, ' here'))) + '</p>' +
      (src ? '<p class="mut">' + esc(src) + '</p>' : '') +
      '<input id="vpnkey" type="password" autocomplete="off" placeholder="tskey-auth-..." value="' + esc(edit.vpnkey || '') + '">' +
      '<div class="row"><button class="b" data-act="vpnsave">Save key</button>' +
      (en ? '<button class="b" data-act="vpntoggle">' + (isOn(en) ? 'Turn off' : 'Turn on') + '</button>' : '') + '</div></section>';
  }
  // Openarc Remote: pair a phone with a one-time code (link and QR code), approve it by its check
  // code, and the list of paired phones. Admin only; the unit answers 400 when it has no Tailcat.
  var pair = null, pairBusy = false, pairAgain = false, pairLink = null, pairEnds = 0, pairAt = 0;
  function loadPair() {
    if (pairBusy) { pairAgain = true; return Promise.resolve(); }   // its answer may be from before this change
    pairBusy = true; pairAgain = false;
    pairAt = Date.now();
    return authPost('/auth/pair_state').then(function (j) {
      pairBusy = false;
      if (pairAgain) return loadPair();   // something changed since this was asked
      pair = j;
      if (!j.code) pairLink = null;
      else pairEnds = Date.now() + j.expires_in * 1000;
      schedule();
    }, function (e) {
      pairBusy = false;
      if (pairAgain) return loadPair();
      // A failed request leaves what is on show, a code or a waiting phone included, for the next try.
      if (!pair) pair = false;
      else if (e && (e.status === 401 || e.status === 403)) loadAuth();   // the admin sign-in may have timed out
      schedule();
    });
  }
  // Which phone a place in the list stands for.
  function phoneMark(id, list) {
    var p = (list || (pair && pair.phones) || []).filter(function (x) { return String(x.id) === String(id); })[0];
    return p ? { id: p.id, is: p.check + '|' + p.name + '|' + p.added } : null;
  }
  function phoneMaster(id, act) {
    authPost('/auth/phone_master', 'id=' + id + '&do=' + act).then(loadPair, function (e) { say(e.message); });
  }
  // The list can change while a question is open, and a new phone can take a removed one's place. So
  // ask the unit again, and only allow the phone the question was about.
  function phoneAllow(m) {
    authPost('/auth/pair_state').then(function (j) {
      var p = m && phoneMark(m.id, j.phones);
      if (p && p.is === m.is) return phoneMaster(m.id, 'on');
      say('That phone is no longer paired.'); loadPair();
    }, function (e) { say(e.message); loadPair(); });
  }
  function qrSvg(q, label) {
    if (!q || !q.size) return '';
    var d = '', n = q.size;
    q.rows.forEach(function (r, y) {
      var run = 0;
      for (var x = 0; x <= n; x++) {
        var on = x < n && (parseInt(r.charAt(x >> 2), 16) >> (3 - (x & 3))) & 1;
        if (on) run++;
        else if (run) { d += 'M' + (x - run + 4) + ' ' + (y + 4) + 'h' + run + 'v1h-' + run + 'z'; run = 0; }
      }
    });
    return '<svg class="qr" viewBox="0 0 ' + (n + 8) + ' ' + (n + 8) + '" role="img" aria-label="' + label + '" shape-rendering="crispEdges">' +
      '<rect width="100%" height="100%" fill="#fff"/><path fill="#000" d="' + d + '"/></svg>';
  }
  function when(t) { return t ? new Date(t * 1000).toLocaleDateString(undefined, { day: 'numeric', month: 'short', year: 'numeric' }) : ''; }
  function freshPair() { if (pair === null || Date.now() - pairAt > (pair ? 15000 : 30000)) loadPair(); }   // on each visit
  function phonesCard() {
    if (!isAdmin()) return '';
    freshPair();
    if (!pair) return '';
    var h = '<section class="glass card">' +
      '<p class="mut">Phones paired here reach this unit from anywhere. ' + tip('They can switch things but not change settings. Master power needs your OK for each phone.') + '</p>';
    var left = Math.max(0, Math.round((pairEnds - Date.now()) / 1000));
    if (pair.code && pairLink) {
      h += '<div class="pair"><p><b>Pair a phone</b></p>' +
        '<p class="mut">Scan it with the other phone, or open it on this one.</p>' +
        qrSvg(pairLink.qr, 'QR code for pairing') +
        '<a class="b wide acc" href="' + esc(pairLink.link) + '">Open in Openarc Remote</a>' +
        '<p class="mut">The code works once and ends in ' + Math.floor(left / 60) + ':' + ('0' + left % 60).slice(-2) + '.</p>' +
        '<button class="b wide" data-act="pairstop">Cancel</button></div>';
    } else if (pair.code) {
      h += '<p class="mut">A pairing code is open on another device.</p><button class="b wide" data-act="pairstop">Cancel it</button>';
    } else {
      h += '<button class="b wide acc" data-act="pairstart">Pair a phone</button>';
    }
    (pair.pending || []).forEach(function (r) {
      h += '<div class="pair ask"><p><b>' + esc(r.name) + '</b> wants to pair</p>' +
        '<p class="mut">Check code <b>' + esc(r.check) + '</b>. <span>' + (r.k === 2 ? 'Approve only if the phone shows the same code.' :
          'This phone says its app is an older version. Approve only if the phone shows the same short code. If it shows a longer one, reject.') + '</span></p>' +
        '<div class="row"><button class="b" data-act="pairno" data-n="' + esc(r.id) + '">Reject</button>' +
        '<button class="b acc" data-act="pairyes" data-n="' + esc(r.id) + '">Approve</button></div></div>';
    });
    var ps = pair.phones || [];
    h += accRow('Paired phones', ps.length ? ps.length + ' of ' + pair.max : 'None', '', '');
    ps.forEach(function (p) {
      var info = [p.added ? 'paired ' + when(p.added) : '', p.seen ? 'last seen ' + when(p.seen) : ''].filter(Boolean).join(', ');
      h += '<div class="acr sub"><span>' + esc(p.name) + (info ? '<br><small class="mut">' + esc(info) + '</small>' : '') + '</span>' +
        '<button class="lnk" data-act="phonedel" data-n="' + p.id + '">Remove</button></div>';
      if (p.master !== undefined)
        h += '<div class="acr sub"><span><small class="mut">' + (p.master ? 'Can switch master power (Beta)' : 'Can\'t switch master power') + '</small></span>' +
          '<button class="lnk" data-act="phonemaster" data-n="' + p.id + '" data-v="' + (p.master ? 'off' : 'on') + '">' + (p.master ? 'Don\'t allow' : 'Allow master power') + '</button></div>';
    });
    h += accRow('Reset remote access', 'New address; every phone pairs again', 'pairreset', 'Reset');
    if (accOpen === 'pairreset')
      h += '<div class="af"><p class="warnt">Every paired phone stops connecting and has to pair again.</p>' +
        '<button class="b wide warn" data-act="pairresetgo">Reset remote access</button></div>';
    // Not while a pairing code is open: its QR code must be the only one on the page.
    return h + '</section>' + (pair.code ? '' : storeCard()) + (masterWarn === 'phone' ? masterSheet() : '');
  }
  // The stores' own badge artwork, unchanged and kept on the unit so it shows without internet.
  // Apple: its badge comes first, black, at least 40 px high. Google: at least as big as the others.
  // The Google image has its clear space built in, so its box is 60 px high for a 40 px badge.
  var APPLE_BADGE = '<svg xmlns="http://www.w3.org/2000/svg" width="119.66407" height="40" viewBox="0 0 119.66407 40">\n  \n  <g>\n    <g>\n      <g>\n        <path d="M110.13477,0H9.53468c-.3667,0-.729,0-1.09473.002-.30615.002-.60986.00781-.91895.0127A13.21476,13.21476,0,0,0,5.5171.19141a6.66509,6.66509,0,0,0-1.90088.627A6.43779,6.43779,0,0,0,1.99757,1.99707,6.25844,6.25844,0,0,0,.81935,3.61816a6.60119,6.60119,0,0,0-.625,1.90332,12.993,12.993,0,0,0-.1792,2.002C.00587,7.83008.00489,8.1377,0,8.44434V31.5586c.00489.3105.00587.6113.01515.9219a12.99232,12.99232,0,0,0,.1792,2.0019,6.58756,6.58756,0,0,0,.625,1.9043A6.20778,6.20778,0,0,0,1.99757,38.001a6.27445,6.27445,0,0,0,1.61865,1.1787,6.70082,6.70082,0,0,0,1.90088.6308,13.45514,13.45514,0,0,0,2.0039.1768c.30909.0068.6128.0107.91895.0107C8.80567,40,9.168,40,9.53468,40H110.13477c.3594,0,.7246,0,1.084-.002.3047,0,.6172-.0039.9219-.0107a13.279,13.279,0,0,0,2-.1768,6.80432,6.80432,0,0,0,1.9082-.6308,6.27742,6.27742,0,0,0,1.6172-1.1787,6.39482,6.39482,0,0,0,1.1816-1.6143,6.60413,6.60413,0,0,0,.6191-1.9043,13.50643,13.50643,0,0,0,.1856-2.0019c.0039-.3106.0039-.6114.0039-.9219.0078-.3633.0078-.7246.0078-1.0938V9.53613c0-.36621,0-.72949-.0078-1.09179,0-.30664,0-.61426-.0039-.9209a13.5071,13.5071,0,0,0-.1856-2.002,6.6177,6.6177,0,0,0-.6191-1.90332,6.46619,6.46619,0,0,0-2.7988-2.7998,6.76754,6.76754,0,0,0-1.9082-.627,13.04394,13.04394,0,0,0-2-.17676c-.3047-.00488-.6172-.01074-.9219-.01269-.3594-.002-.7246-.002-1.084-.002Z" fill="#a6a6a6"/>\n        <path d="M8.44483,39.125c-.30468,0-.602-.0039-.90429-.0107a12.68714,12.68714,0,0,1-1.86914-.1631,5.88381,5.88381,0,0,1-1.65674-.5479,5.40573,5.40573,0,0,1-1.397-1.0166,5.32082,5.32082,0,0,1-1.02051-1.3965,5.72186,5.72186,0,0,1-.543-1.6572,12.41351,12.41351,0,0,1-.1665-1.875c-.00634-.2109-.01464-.9131-.01464-.9131V8.44434S.88185,7.75293.8877,7.5498a12.37039,12.37039,0,0,1,.16553-1.87207,5.7555,5.7555,0,0,1,.54346-1.6621A5.37349,5.37349,0,0,1,2.61183,2.61768,5.56543,5.56543,0,0,1,4.01417,1.59521a5.82309,5.82309,0,0,1,1.65332-.54394A12.58589,12.58589,0,0,1,7.543.88721L8.44532.875H111.21387l.9131.0127a12.38493,12.38493,0,0,1,1.8584.16259,5.93833,5.93833,0,0,1,1.6709.54785,5.59374,5.59374,0,0,1,2.415,2.41993,5.76267,5.76267,0,0,1,.5352,1.64892,12.995,12.995,0,0,1,.1738,1.88721c.0029.2832.0029.5874.0029.89014.0079.375.0079.73193.0079,1.09179V30.4648c0,.3633,0,.7178-.0079,1.0752,0,.3252,0,.6231-.0039.9297a12.73126,12.73126,0,0,1-.1709,1.8535,5.739,5.739,0,0,1-.54,1.67,5.48029,5.48029,0,0,1-1.0156,1.3857,5.4129,5.4129,0,0,1-1.3994,1.0225,5.86168,5.86168,0,0,1-1.668.5498,12.54218,12.54218,0,0,1-1.8692.1631c-.2929.0068-.5996.0107-.8974.0107l-1.084.002Z"/>\n      </g>\n      <g id="_Group_" data-name="&lt;Group&gt;">\n        <g id="_Group_2" data-name="&lt;Group&gt;">\n          <g id="_Group_3" data-name="&lt;Group&gt;">\n            <path id="_Path_" data-name="&lt;Path&gt;" d="M24.76888,20.30068a4.94881,4.94881,0,0,1,2.35656-4.15206,5.06566,5.06566,0,0,0-3.99116-2.15768c-1.67924-.17626-3.30719,1.00483-4.1629,1.00483-.87227,0-2.18977-.98733-3.6085-.95814a5.31529,5.31529,0,0,0-4.47292,2.72787c-1.934,3.34842-.49141,8.26947,1.3612,10.97608.9269,1.32535,2.01018,2.8058,3.42763,2.7533,1.38706-.05753,1.9051-.88448,3.5794-.88448,1.65876,0,2.14479.88448,3.591.8511,1.48838-.02416,2.42613-1.33124,3.32051-2.66914a10.962,10.962,0,0,0,1.51842-3.09251A4.78205,4.78205,0,0,1,24.76888,20.30068Z" fill="#fff"/>\n            <path id="_Path_2" data-name="&lt;Path&gt;" d="M22.03725,12.21089a4.87248,4.87248,0,0,0,1.11452-3.49062,4.95746,4.95746,0,0,0-3.20758,1.65961,4.63634,4.63634,0,0,0-1.14371,3.36139A4.09905,4.09905,0,0,0,22.03725,12.21089Z" fill="#fff"/>\n          </g>\n        </g>\n        <g>\n          <path d="M42.30227,27.13965h-4.7334l-1.13672,3.35645H34.42727l4.4834-12.418h2.083l4.4834,12.418H43.438ZM38.0591,25.59082h3.752l-1.84961-5.44727h-.05176Z" fill="#fff"/>\n          <path d="M55.15969,25.96973c0,2.81348-1.50586,4.62109-3.77832,4.62109a3.0693,3.0693,0,0,1-2.84863-1.584h-.043v4.48438h-1.8584V21.44238H48.4302v1.50586h.03418a3.21162,3.21162,0,0,1,2.88281-1.60059C53.645,21.34766,55.15969,23.16406,55.15969,25.96973Zm-1.91016,0c0-1.833-.94727-3.03809-2.39258-3.03809-1.41992,0-2.375,1.23047-2.375,3.03809,0,1.82422.95508,3.0459,2.375,3.0459C52.30227,29.01563,53.24953,27.81934,53.24953,25.96973Z" fill="#fff"/>\n          <path d="M65.12453,25.96973c0,2.81348-1.50586,4.62109-3.77832,4.62109a3.0693,3.0693,0,0,1-2.84863-1.584h-.043v4.48438h-1.8584V21.44238H58.395v1.50586h.03418A3.21162,3.21162,0,0,1,61.312,21.34766C63.60988,21.34766,65.12453,23.16406,65.12453,25.96973Zm-1.91016,0c0-1.833-.94727-3.03809-2.39258-3.03809-1.41992,0-2.375,1.23047-2.375,3.03809,0,1.82422.95508,3.0459,2.375,3.0459C62.26711,29.01563,63.21438,27.81934,63.21438,25.96973Z" fill="#fff"/>\n          <path d="M71.71047,27.03613c.1377,1.23145,1.334,2.04,2.96875,2.04,1.56641,0,2.69336-.80859,2.69336-1.91895,0-.96387-.67969-1.541-2.28906-1.93652l-1.60937-.3877c-2.28027-.55078-3.33887-1.61719-3.33887-3.34766,0-2.14258,1.86719-3.61426,4.51855-3.61426,2.624,0,4.42285,1.47168,4.4834,3.61426h-1.876c-.1123-1.23926-1.13672-1.9873-2.63379-1.9873s-2.52148.75684-2.52148,1.8584c0,.87793.6543,1.39453,2.25488,1.79l1.36816.33594c2.54785.60254,3.60645,1.626,3.60645,3.44238,0,2.32324-1.85059,3.77832-4.79395,3.77832-2.75391,0-4.61328-1.4209-4.7334-3.667Z" fill="#fff"/>\n          <path d="M83.34621,19.2998v2.14258h1.72168v1.47168H83.34621v4.99121c0,.77539.34473,1.13672,1.10156,1.13672a5.80752,5.80752,0,0,0,.61133-.043v1.46289a5.10351,5.10351,0,0,1-1.03223.08594c-1.833,0-2.54785-.68848-2.54785-2.44434V22.91406H80.16262V21.44238H81.479V19.2998Z" fill="#fff"/>\n          <path d="M86.065,25.96973c0-2.84863,1.67773-4.63867,4.29395-4.63867,2.625,0,4.29492,1.79,4.29492,4.63867,0,2.85645-1.66113,4.63867-4.29492,4.63867C87.72609,30.6084,86.065,28.82617,86.065,25.96973Zm6.69531,0c0-1.9541-.89551-3.10742-2.40137-3.10742s-2.40039,1.16211-2.40039,3.10742c0,1.96191.89453,3.10645,2.40039,3.10645S92.76027,27.93164,92.76027,25.96973Z" fill="#fff"/>\n          <path d="M96.18606,21.44238h1.77246v1.541h.043a2.1594,2.1594,0,0,1,2.17773-1.63574,2.86616,2.86616,0,0,1,.63672.06934v1.73828a2.59794,2.59794,0,0,0-.835-.1123,1.87264,1.87264,0,0,0-1.93652,2.083v5.37012h-1.8584Z" fill="#fff"/>\n          <path d="M109.3843,27.83691c-.25,1.64355-1.85059,2.77148-3.89844,2.77148-2.63379,0-4.26855-1.76465-4.26855-4.5957,0-2.83984,1.64355-4.68164,4.19043-4.68164,2.50488,0,4.08008,1.7207,4.08008,4.46582v.63672h-6.39453v.1123a2.358,2.358,0,0,0,2.43555,2.56445,2.04834,2.04834,0,0,0,2.09082-1.27344Zm-6.28223-2.70215h4.52637a2.1773,2.1773,0,0,0-2.2207-2.29785A2.292,2.292,0,0,0,103.10207,25.13477Z" fill="#fff"/>\n        </g>\n      </g>\n    </g>\n    <g id="_Group_4" data-name="&lt;Group&gt;">\n      <g>\n        <path d="M37.82619,8.731a2.63964,2.63964,0,0,1,2.80762,2.96484c0,1.90625-1.03027,3.002-2.80762,3.002H35.67092V8.731Zm-1.22852,5.123h1.125a1.87588,1.87588,0,0,0,1.96777-2.146,1.881,1.881,0,0,0-1.96777-2.13379h-1.125Z" fill="#fff"/>\n        <path d="M41.68068,12.44434a2.13323,2.13323,0,1,1,4.24707,0,2.13358,2.13358,0,1,1-4.24707,0Zm3.333,0c0-.97607-.43848-1.54687-1.208-1.54687-.77246,0-1.207.5708-1.207,1.54688,0,.98389.43457,1.55029,1.207,1.55029C44.57522,13.99463,45.01369,13.42432,45.01369,12.44434Z" fill="#fff"/>\n        <path d="M51.57326,14.69775h-.92187l-.93066-3.31641h-.07031l-.92676,3.31641h-.91309l-1.24121-4.50293h.90137l.80664,3.436h.06641l.92578-3.436h.85254l.92578,3.436h.07031l.80273-3.436h.88867Z" fill="#fff"/>\n        <path d="M53.85354,10.19482H54.709v.71533h.06641a1.348,1.348,0,0,1,1.34375-.80225,1.46456,1.46456,0,0,1,1.55859,1.6748v2.915h-.88867V12.00586c0-.72363-.31445-1.0835-.97168-1.0835a1.03294,1.03294,0,0,0-1.0752,1.14111v2.63428h-.88867Z" fill="#fff"/>\n        <path d="M59.09377,8.437h.88867v6.26074h-.88867Z" fill="#fff"/>\n        <path d="M61.21779,12.44434a2.13346,2.13346,0,1,1,4.24756,0,2.1338,2.1338,0,1,1-4.24756,0Zm3.333,0c0-.97607-.43848-1.54687-1.208-1.54687-.77246,0-1.207.5708-1.207,1.54688,0,.98389.43457,1.55029,1.207,1.55029C64.11232,13.99463,64.5508,13.42432,64.5508,12.44434Z" fill="#fff"/>\n        <path d="M66.4009,13.42432c0-.81055.60352-1.27783,1.6748-1.34424l1.21973-.07031v-.38867c0-.47559-.31445-.74414-.92187-.74414-.49609,0-.83984.18213-.93848.50049h-.86035c.09082-.77344.81836-1.26953,1.83984-1.26953,1.12891,0,1.76563.562,1.76563,1.51318v3.07666h-.85547v-.63281h-.07031a1.515,1.515,0,0,1-1.35254.707A1.36026,1.36026,0,0,1,66.4009,13.42432Zm2.89453-.38477v-.37646l-1.09961.07031c-.62012.0415-.90137.25244-.90137.64941,0,.40527.35156.64111.835.64111A1.0615,1.0615,0,0,0,69.29543,13.03955Z" fill="#fff"/>\n        <path d="M71.34816,12.44434c0-1.42285.73145-2.32422,1.86914-2.32422a1.484,1.484,0,0,1,1.38086.79h.06641V8.437h.88867v6.26074h-.85156v-.71143h-.07031a1.56284,1.56284,0,0,1-1.41406.78564C72.0718,14.772,71.34816,13.87061,71.34816,12.44434Zm.918,0c0,.95508.4502,1.52979,1.20313,1.52979.749,0,1.21191-.583,1.21191-1.52588,0-.93848-.46777-1.52979-1.21191-1.52979C72.72121,10.91846,72.26613,11.49707,72.26613,12.44434Z" fill="#fff"/>\n        <path d="M79.23,12.44434a2.13323,2.13323,0,1,1,4.24707,0,2.13358,2.13358,0,1,1-4.24707,0Zm3.333,0c0-.97607-.43848-1.54687-1.208-1.54687-.77246,0-1.207.5708-1.207,1.54688,0,.98389.43457,1.55029,1.207,1.55029C82.12453,13.99463,82.563,13.42432,82.563,12.44434Z" fill="#fff"/>\n        <path d="M84.66945,10.19482h.85547v.71533h.06641a1.348,1.348,0,0,1,1.34375-.80225,1.46456,1.46456,0,0,1,1.55859,1.6748v2.915H87.605V12.00586c0-.72363-.31445-1.0835-.97168-1.0835a1.03294,1.03294,0,0,0-1.0752,1.14111v2.63428h-.88867Z" fill="#fff"/>\n        <path d="M93.51516,9.07373v1.1416h.97559v.74854h-.97559V13.2793c0,.47168.19434.67822.63672.67822a2.96657,2.96657,0,0,0,.33887-.02051v.74023a2.9155,2.9155,0,0,1-.4834.04541c-.98828,0-1.38184-.34766-1.38184-1.21582v-2.543h-.71484v-.74854h.71484V9.07373Z" fill="#fff"/>\n        <path d="M95.70461,8.437h.88086v2.48145h.07031a1.3856,1.3856,0,0,1,1.373-.80664,1.48339,1.48339,0,0,1,1.55078,1.67871v2.90723H98.69v-2.688c0-.71924-.335-1.0835-.96289-1.0835a1.05194,1.05194,0,0,0-1.13379,1.1416v2.62988h-.88867Z" fill="#fff"/>\n        <path d="M104.76125,13.48193a1.828,1.828,0,0,1-1.95117,1.30273A2.04531,2.04531,0,0,1,100.73,12.46045a2.07685,2.07685,0,0,1,2.07617-2.35254c1.25293,0,2.00879.856,2.00879,2.27V12.688h-3.17969v.0498a1.1902,1.1902,0,0,0,1.19922,1.29,1.07934,1.07934,0,0,0,1.07129-.5459Zm-3.126-1.45117h2.27441a1.08647,1.08647,0,0,0-1.1084-1.1665A1.15162,1.15162,0,0,0,101.63527,12.03076Z" fill="#fff"/>\n      </g>\n    </g>\n  </g>\n</svg>';
  var GOOGLE_BADGE = 'iVBORw0KGgoAAAANSUhEUgAAAoYAAAD6CAMAAAALK3bYAAAB3VBMVEVHcExXV1deXl5mZmZubm5hYWF4eHiUlJSmpqaNjY1zc3NcXFydnZ2EhISSkpJoaGhJSUkqKioVFRUAAAAfHx9zc3OcnJw0NDR9fX2Hh4c+Pj5TU1NZWVlqamoKCgp9fX1eXl4gICBAQEBwcHAQEBCAgIBgYGAwMDBQUFAHFQoXSiQdXy8nfj4kdDkaVCoQNRqzs7Pm5ubq6ur////i4uKRkZHd3d3y8vLFxcXs7Oz4+Pjj4+Pu7u7Z2dkqiUQ0qFMxnk4DCwXR0dHz8/Ofn5/V1dXv7+/39/eIiIgKIBAulEkNKhVra2utra25ubn19fX29vbAwMDp6el6enr09PQUPx/g4ODw8PAhaTSXl5ckXWPl5eW7u7syZLg6ja/x8fE6ddZChfQ9krfNzc04pE7JrxNuUwI6pU7WuBP7vATcpQQ/LwE7pk6tggMfGAE9p05+XgIQDADssQReRwI/qU69jgOddgNAqU5POwGOagKQkJCgoKDNmQOwsLDQ0NA8qFQvIwE1ply5sDdMgenFeEvKT1nqQzXwcSPobiGwMig5GArOOy9JFRHcPzJ1IhuTKiEPBAM7EQ1YGRSiLiUdCAdLgem/NytJgOhnHReEJh4sDQpIgOhHgOhFf+dGRnWH0GEdAAAAIHRSTlMAOq/Z78f6////9pD//v//////////////////aub//U59rgoAABDaSURBVHgB7NhVYutAEEXBkUk3McqCMOx/k48ZQ+OvqjWcge4CAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAD+gmc0XX8By1pSTW67a/ATOztflhJpFG/iDdl5OZb4J/EU7K6fQbPPJbn/oumMPHwxddxinfHLelOrWbT7adz384uIyH5011Svc5IPx2MMfdFf5oF2foMLpuoe/uKl/HzZtkmno4a+6KclZqWirQv5rmJKcl2rmKuQJLvLBrFTSbJJc9zyB/+G2VLJIMvbwX7uK12Gb5NjDf3X1rsNlkn0PT3CV5LbUsErS9fAE10nuar3Jux6e4j7JQ6mg8SbzdFfJplQwS3Lo4UkekzSVdtddD09yU2lls5AhT9fJEBmCDJEhyBAZggyRIbxn376WWtehMI7fnvv1BBJyoaN8NJ9o43SH3nuH93+HgxmQo8TE7Bm8TtP/zoxmaZcfLVLe8gy/TEg5I6WikQI3SSSD8SQVhW/PVLHIFsk4lJKc8rXh2EBBPHmGs3PzCwuLS8v0tyVXdAN5q3rk/13DaY1oDeMFVLQObNC0RTa5qRMA+FM3Q0XOhkaS7RewIYkjz3B5K/2otdSmvyPRMSjq9pRl9dsMzXcYRv0ERSYeHQA0HYaGg6Fn2F5IR2rNEX9hArd+VCvDcACnwYrjPhtyM/QMt1up284uMbe3AQANHby1ot8fkoKVLBJEQr63D2DfftBlWLWI/nhXn/wKgpngQGcADtfVqPtE8DL0DGdb6USLs8RZeATArIjPxybQjRxWk60BWCM3u75i0V6ucNCz+xkAOLYDcpYdz5CX4VZaFuePiOIEQDcmm1rJIqqPYZTAtaXWAWycfg7QCXAWe4acDM/T8lrnxFUHwCByZVKNDPP9Tpz91EX+IfXJcJgBRnmGjAx30q9a2CWWhAEuT8mtRoaRATZmSr4gDz8GNFQTQM8z5GO4nE7pqk0MXQNIiI9hr2y/IQBtB0iT4/MM2RjepNNqLVH9rQM4ZWSogcOJ/cQtcCvsgDsATc+QjeH9Qzq1nWWquxMgiaYxDGzyJxiulu5ngEzaAeoRyIaeIRfDp+cKh+nCLNVbA9ClZ8jhxMvXwQ8wtPu59fPxxYDTSyARniETw+fnSofpfJvqzIyy2EDRSS0M3f2cX5+HIwNylh0+hp7h80taUWuO7auhQZH+G78aUjQAzmI+hp5htcN0a5fpZ8NskqGRNsH0s2Fe7xAwio+hZ1jtMD/fY/lNWX4UN4CTv+035TylAfQYGXqG1Q7t+R7T64ZhBvz62143fC8e5AJ5GHqG33e4c853itIBcM1+iuIOOAbQ7DMy9Axzh9UtbDOdKc9cAkbwniknwg4obGbgY+gZVju053sMN2wo3ABwzHvD5nI4MeD0EjjjY+gZft9ha6n2+4bieJA/i/ruGw5K7hu+lgy4AMDL0DOsdmgvZ9d5+/paNwCgG1kVQZH8EYbF7eu3NnUGAOuqZEA0YGfoGboOWc/3wgRu5ov3ovwAw7L3opwdq9IBvUN2hp6h65D1fM99Z15jRVGtDMffmRd+MUAZfoaeYblDnsvZct/cIk/ra0Gfmd9nmFUzzJMHpe9TNs4AijeAjJmhZ+g65D7fE1LGUioHi5so1tonp0hKSVWLisXx6HK74fizItY8Q9dhRVezf7FzF0YMAzEABItQBz+UvoJmpu7DjJrIwbsa1vAo1EswfNzh+654+OVgqHdovzmbYKh3aL++RzDUO+xpfY9gqHQ4Gk/EMoKh3uF05nl+IGYRDPUOw4XCRVEsNhEM9Q6TmbcpzYSMg+HCoUbhorwQsgqGCoflzDusCoRsg+HCoU7hopovs0UwVDhsZt5ZeSpkGgwXDpUKF/mtkGUwXDjUKlxUxUKGwXDhUK1wUZcZ7D0cLC/1cg4lMLzs8LLCw/Kn1vfcnL37SHMet9YAvIizApAInGMlmACTe21PnHO2iZ907PDnnMNWnSp9pA6kwyrqeQolfhO7u6H8CoE6QPXBXyVmq+m0szFEh7xCPveue/FG5eR3MnR0G6Lg5MXlMVysK7ZTG0PGoUQh5s90jTTB84m3AWLjzxLoOvF80mD5ds3GkHOICiX5Ay2NGnw5QdXOsJhoN4Zih6jwKA7b5PcltbUzLGd0G0ORQ1QozaJLiHrwh5J1/QxLsRtDsUNUKMhPligc/eGM+s4y9HZjKHaICgWRF9245CcJvbFNZ0xIHtPdXYbebgylDlGhID8nYdRE29BpANon/KTuLkPvNoYyh6hQlOuMyFnRNNokUFg9Q+SluwxTjo2hyOFfUKEofyVRArNmxOgBFdbPEKNGfxG7MRQ4/Nvff7w0st9SWugKiY/lFdbLEJL9eeLG8HD+8c8fH4eh84LJn7N0VxnSCLPDjeEBhV99/c2PjzIoB16hPHUzhO9hvzE8rPDr5Q5JkM7Dp3CCDGFYDhtDgcLFDu+RINHDh3CKDOGbuDEUKFzs8AcLPluf1Mky1BtDscLlDn8jqcIe/HkMnSxD2hiKFS53+Cviw3YESW8MN4YChUsd/p4EsSusT5Ttw38zmIb2xLVnzXLrqBzdmfDfmE7M0LWZv4mUoSszhJc4ep/gNZ4KQ16h2OE9wZAM124VXS/ajv4qKReIaROhWezV4T0IyWiicJaeYcjcceqVmCFz/T4W2tngISmri9uF8yiaJ5xnqJ8hr1Do8PcChbBOHul6aZOkTFubJCle1NlPkjoCeSzD+R0nI2XIvAkD286Nfp5eT3tRUxxkcv0MeYUSh/LjG242JqvRM2lpFoc9IRibpUt+HltmWHr8US9laC4fjWtnPZPoJlf+Y/EnAVU/Q16hwKH8MJvmRpWELonKtK3nY/ihkQvPkH/8US1j2PiLaKZd79kkh69s/vYpfN71M0SFcoe//ytJ0+wZqhpTykWD5AsZBQrnI1bvxQwZhZhRyxliH5yZdtyTB4c4nHOvpamdIa9Q4FB+ig2OR+X/xqThFfDArC+n5ZvJGOpYbi1mqLK/jNptp5Lf+1Vr+cE34WBdO0NUKHX4Gzj29bgMJwoGY0w/csDwg0z/bZbxdg1T5uNjNsaEgwwHXHnbpusjDvdFhtlcZvqUe4YrIA3GWJPTtBxJJ25ubbFJ7QxRodThH35BdHyGdjqIJqPPLQW/89Ng2N0O3I1X/07Pi618OKepTZnhdEqXLJ3FJnx0nmExI9drtpejrpo/ho/oNHELlKTrZwgKBQ7hvNfjMzQ4C/ej5obWvPMvNHfXZt7MMCsglmHAx5/fIi9mGDU/eHfzynM94rpEMR2fwv61coaoUOZQfvo1w0YtZZg5hTi4qmkvl/nHTbMyH8usxFmGDT5++fVIGY6qOIdUfRoIoiMqG+BJzRcoqnqGqFDmsDwplK+U5Qw19iKYdtIVOHSEyRN3HY+VujLDzAx8LsNEbxHDQe9bymjNPit8UmguwoupmyGvkHd4k7+MokDWormhLfrFS7rljkEnvNQxoClMKDJMO4vt6a+KSxjG7vCKujMmhGysg8ee9Pd5rtQ3tTOUKASH8nPkih/OILluOF69vxkn9nwP5vAzKiJPaMrwd8YwdDO4qk9+EidmGK2m/QyViZPfwwMytPOv0ABvTdUMeYVsvr3JqZo40dcLGjdXvtryL7R27y9oCry48mQqcQzB5wDrCKDSallvGINBryxDlf0sCRlSgtfLLFqqZShRCA5vdMZwu+RNg7cfEJWKdgxMnGg30LV25f5jKDA0ME01UXIqqGioZNrZ5EuZ9uvj9B8jVcoQFMpz/wHdILCGkLeNRFpwoScjHA7YJSRTnhmYAwy7JnsI1HqtxLD35cwqh91kMDDVMlyu8OEjumGifELdo68yQ6iK2cfQ7DI0coYX+KKfJFiCrMDQ+D2Zdf95MjXWlTJcrvDxExJGMCqPYrH2FjH0TM3tigwbL2CoUN4AJmtkuFzh02d08+jElwmWeXl9rEE5LxuUmWXJ2gwD3P3ZDZt2nDKEVi2QdFUyXK7w/nNaI/CBOpnXgVZdonREttwhZyHDDLrWY+jYE5ebOHtV3dWkuYXnWC1DucKHL2il6CTbnDdM1tRx2QUbt/eCTVOeT8XiBRtINIroGAwNf6OEDPElN5f/r6uYoVjh4yfPaLW05XrR8rlXq12+9vjRW/7HRoahgmVJR5BVGQbm6XN9vPVnGRp4k2plKFb48hWtGJwAubJCpHKsH/Mi3wUzDCmWarqUXp9hx78Xu68GZom1MnwtVPjmOa0blQ791QkdpiVX65Y2AGrDd4YMw76wDUSPsVmdYcM+KV/cwZB0tQyFCh+/oNXTHdjfacGpQ0cIjC/0irJCr7S40EvNnxH0n71emWHLPilgqJg9EFUyFCpcc1KIKsqLTm0jc15+qew1LS97nf6LVlr2mucOoduOzToMmWoyeFJ+0rtjVK0MZQrvv6LjxHpMzPbso9VNO3hMz41DyepzmoNoE0ATdmueI7MJIPl9DFWab0LAb0G/AkN4WyK3MwEZNh4yUKUM30oUPnxOR4v1kuRpETLudbKFLVEuIW/TmZ7dEoUf49gba4Z0aEtUix+8aac3yasw1Anqu4wxg5+EIAFfVaUMJQofv6NjpkueC98XrrVB1EiKbEsMafDFjHoFhgefVeF7HKlOhhKF75/RceNGvz/JzuXKFAi3y+fFDPUoU3gDhjoKGeK0wtbJUKDw/gc6fowX/JVNTHOzw0N6miQvZUg6FBWuw5Dv8ofAMTR4taZChh+/kpVzHT+qLCEZ+VFKZoer7Cglu/goJeoL34J1GPIOR80y1Alefn0MP321QjnXehATj1DLD5Zz3MFyIisqLDxYDlfduKhdkSHpYWcTH8tQ+fOo6hiCQlk51/Gj7TA3mDsqR7ejpNJFmSgpkW4GfFxNE4YOztzEm8jqXsN5HGEk7fARxo6I+nCWQlFwdQy/BwrF5VzHT9P24SyDsY4ORbV9EJz669osOJtY2/7MWofHvGUSnFMcequO9d00/HHJzJjc1Mfw/z9/JS/nOsXoav5MgYF+uzaGX76Sl3OdZBq4Gn6Lg1WWFTJ8JC/nOoE0gy7twmrolsfCpevqGNJDWTnXCUS30fu+1MdU0xmaKhm+KJdznVRcTtxmgba2P+fndZUM6U25nOuUktjiQZcqmRrCboE6Gb56zJdznViMZxy6BH3MLQ5euq6UIX14zJdznVSwosqoizO6oATidgf+IHOtDOnZfb6c61TC7EOYHY6equkMu9oYYl682a4UUvbF2FqmFJHqY4j58O7p/fsvn3CFNJvDXM2Moq2TIWZLrlQhnve6Maw/hi9erObSdU93geEWF5jixWo6Q682hvWHKR4cGqognTmLpTvDcIvuzBD+k2yaf7dbVwmOAzEQQDvgcU3YMQzD/S+5zEydpfcOoC9JVf3/wRpiDcEaYg3BGv4HrOHi29cQbiqt4fzZ3EPPN+Exyaz8erMk+/6bwFWyKTW0ya7/FnCf5KHUcPat5RCuk9yVGppvTWW4SnJbqmiTHPuvgi7JttSxTDL2XwW7JPNSx2yT5Lr/CrhJsi21LJJMQ/9FcJFn5qWa7Vf3EIYpyarUM2u/sofQTUnOS03rTZLpuv8C9MKcz0r9Pcx47D8Buqs8065LZes2z+27Hj5wcZn6v/Cl2TYv7PaHrjv28MzQdYdxygurWTmFxSbwGe28nMhs2QY+oV2UU2rO2sB7zlfrcnKz+WIJrzTzWQEAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAA3noK1lrK6lVlJMwAAAAASUVORK5CYII=';
  var SITE_QR = { size: 25, rows: 'fea5bf8 8254a08 ba5bae8 ba99ae8 bafbae8 82c0208 feaabf8 00c4000 8bcd7c8 785f4d0 db915e0 64aadb0 a6d6778 adc9890 2f9f9e0 00549b0 da6cfe0 00e7880 fec0a80 824a8f8 bab6fe8 ba29738 ba7fe50 82353f0 fe8d038'.split(' ') };   // https://openarc.au, which links to both stores
  function storeCard() {
    return '<section class="glass card"><h3>Get the app</h3>' +
      '<p class="mut">Optional and paid. This page is free and will stay free.</p>' +
      '<div class="stores">' +
      '<a href="https://apps.apple.com/app/id6848922802" target="_blank" rel="noopener"><img class="apl" alt="Download on the App Store" src="data:image/svg+xml,' + encodeURIComponent(APPLE_BADGE) + '"></a>' +
      '<a href="https://play.google.com/store/apps/details?id=app.openarc.remote" target="_blank" rel="noopener"><img class="gpl" alt="Get it on Google Play" src="data:image/png;base64,' + GOOGLE_BADGE + '"></a></div>' +
      '<div class="storeqr">' + qrSvg(SITE_QR, 'QR code for openarc.au') + '<p class="mut">Scan this to get it on your phone.</p></div>' +
      '<p class="mut legal">Apple and the Apple Logo are trademarks of Apple Inc. Google Play and the Google Play logo are trademarks of Google LLC.</p></section>';
  }
  // While a code or a request is open, the card follows the unit every 3 seconds.
  setInterval(function () {
    if (view === 'settings' && isAdmin() && (spage === 'net' || spage === 'phones') && pair && (pair.code || (pair.pending || []).length)) { if (!pairBusy) loadPair(); }
    else if (pair && pair.code) schedule();
  }, 3000);

  // AtomS3R only: the screen's settings. Other boards have none of these entities, so no rows for them.
  // This browser's timezone as the unit's "Timezone" text: "Name|std|dst|M.w.d.secs|M.w.d.secs",
  // offsets in seconds positive west of UTC as in POSIX. The DST rules come from the two offset
  // changes this year; times are local wall time before each change.
  var tzMemo = null;   // the scan below takes about 730 date sums: do it once per page load
  function browserTz() {
    if (tzMemo === null) tzMemo = scanTz();
    return tzMemo;
  }
  function scanTz() {
    var name = '';
    try { name = Intl.DateTimeFormat().resolvedOptions().timeZone || ''; } catch (e) { name = ''; }
    name = name.replace(/\|/g, '');
    function off(t) { return -new Date(t).getTimezoneOffset() * 60; }   // seconds, east positive
    var y = new Date().getFullYear(), day = 86400000, tr = [];
    for (var t = Date.UTC(y, 0, 1); t < Date.UTC(y + 1, 0, 1); t += day) {
      if (off(t) === off(t + day)) continue;
      var lo = t, hi = t + day;
      while (hi - lo > 60000) {
        var mid = lo + Math.floor((hi - lo) / 120000) * 60000;
        if (off(mid) === off(lo)) lo = mid; else hi = mid;
      }
      tr.push({ at: hi, from: off(lo), to: off(hi) });
    }
    // No daylight saving, or not two changes this year (Morocco, for one): keep today's offset all year.
    if (tr.length !== 2) return name + '|' + -off(Date.now());
    var dst = Math.max(tr[0].to, tr[1].to), std = Math.min(tr[0].to, tr[1].to);
    function rule(x) {
      var d = new Date(x.at + x.from * 1000), dom = d.getUTCDate(), m = d.getUTCMonth();
      var dim = new Date(Date.UTC(d.getUTCFullYear(), m + 1, 0)).getUTCDate();
      var wk = dom + 7 > dim ? 5 : Math.ceil(dom / 7);
      return (m + 1) + '.' + wk + '.' + d.getUTCDay() + '.' + (d.getUTCHours() * 3600 + d.getUTCMinutes() * 60);
    }
    var start = tr[0].to === dst ? tr[0] : tr[1], end = start === tr[0] ? tr[1] : tr[0];
    return name + '|' + -std + '|' + -dst + '|' + rule(start) + '|' + rule(end);
  }
  var tzTried = false;
  // The unit's timezone, and a button to use this device's when it differs (for example, when
  // the page is opened from home while the van is somewhere else).
  function tzRow() {
    var e = find(/^timezone$/i, 'text');
    if (!e) return '';
    var unit = (e.state || '').split('|')[0], mine = browserTz().split('|')[0];
    return '<p class="mut">Timezone: ' + esc(unit || 'not set (UTC)') + '.</p>' +
      (mine && mine !== unit ? '<button class="b wide" data-act="settz">Use this device\'s timezone (' + esc(mine) + ')</button>' : '');
  }
  function setTz() {
    var e = find(/^timezone$/i, 'text');
    return e ? post('text', e.name, 'set', '?value=' + encodeURIComponent(browserTz())) : Promise.reject(new Error('no timezone'));
  }
  function scrSel(rx, label) {
    var e = find(rx, 'select');
    if (!e) return '';
    var h = '<label>' + label + '<select data-act="sel" data-n="' + esc(e.name) + '">';
    (opts[e.name] || [e.state]).forEach(function (o) { h += '<option value="' + esc(o) + '"' + (o === e.state ? ' selected' : '') + '>' + esc(o) + '</option>'; });
    return h + '</select></label>';
  }
  // What the unit is fitted in, on the first Settings page and in the setup.
  function fittedSel() {
    var h = scrSel(/^fitted in$/i, 'Fitted in');
    if (!h || !unitNamed() || ownName() || view === 'setup' && (edit.ttl || '').trim() && !isFitted(edit.ttl)) return h;
    var m = 'Give the unit a name to use it here.';
    return h + '<p class="mut">' + (view === 'setup' ? m : '<button class="lnk" data-act="view" data-n="settings/look">' + m + '</button>') + '</p>';
  }
  // A title that is only one of the choices follows the choice. A name the owner typed stays.
  function setFitted(o) {
    var e = find(/^fitted in$/i, 'select'), t = find(/^page title$/i, 'text');
    if (e) e.state = o;
    if (!t || !isFitted(o) || t.state && !isFitted(t.state)) return;
    if (edit.ttl !== undefined && isFitted(edit.ttl)) edit.ttl = undefined;
    if (t.state === o) return;
    t.state = o; applyLook();
    post('text', t.name, 'set', '?value=' + encodeURIComponent(o));
  }
  function scrNum(rx, label, from, to, step, unit) {
    var e = find(rx, 'number');
    if (!e) return '';
    var cur = typeof e.value === 'number' ? e.value : parseFloat(e.state), h = '<label>' + label + '<select data-act="numsel" data-n="' + esc(e.name) + '">';
    for (var v = from; v <= to; v += step) h += '<option value="' + v + '"' + (v === cur ? ' selected' : '') + '>' + v + unit + '</option>';
    return h + '</select></label>';
  }
  function scrPage(rx, label) {
    var e = find(rx, 'switch');
    if (!e) return '';
    var on = isOn(e);
    return '<label>' + label + '<select data-act="swsel" data-n="' + esc(e.name) + '"><option value="on"' + (on ? ' selected' : '') +
      '>Shown</option><option value="off"' + (on ? '' : ' selected') + '>Hidden</option></select></label>';
  }
  function brightCard() {
    if (!find(/^screen brightness$/i, 'number')) return '';
    var tze = find(/^timezone$/i, 'text');
    // A unit with no timezone takes this browser's the first time an admin opens these settings.
    if (tze && !tze.state && !tzTried && isAdmin()) { tzTried = true; setTimeout(function () { setTz().catch(function () {}); }, 0); }
    var night = find(/^screen night mode$/i, 'select'), hours = find(/^screen night is$/i, 'select');
    var h = '<section class="glass card">' +
      scrNum(/^screen brightness$/i, 'Brightness', 10, 100, 10, '%') +
      scrSel(/^screen off after$/i, 'Screen off after') +
      scrSel(/^screen night mode$/i, 'At night');
    if (night && night.state !== 'Off') {
      h += scrSel(/^screen night is$/i, 'Night is');
      if (hours && hours.state === 'Set hours')
        h += '<div class="row">' + scrNum(/^screen night starts$/i, 'From', 0, 23, 1, ':00') + scrNum(/^screen night ends$/i, 'Until', 0, 23, 1, ':00') + '</div>' +
          '<p class="mut">Needs the time from the internet.</p>' +
          tzRow();
      else h += '<p class="mut">Night starts 15 minutes after the solar panel goes dark.</p>';
    }
    return h + '</section>';
  }
  function pagesCard() {
    var h = scrPage(/^screen charging page$/i, 'Charging') + scrPage(/^screen tanks page$/i, 'Tanks') +
      scrPage(/^screen connections page$/i, 'Connections') + scrPage(/^screen address page$/i, 'Address and QR code') +
      scrSel(/^screen home page after$/i, 'Back to the battery page after');
    return h && '<section class="glass card"><p class="mut">Tap the screen for the next page. ' + tip('Hold for two seconds to go to the battery page.') + '</p>' + h +
      (find(/^screen show address$/i, 'button') && isOn(find(/^screen address page$/i, 'switch')) ? '<button class="b wide" data-act="scrshow">Show the address on the screen</button>' : '') + '</section>';
  }
  function chipCard() {
    var c = scrSel(/^screen chip$/i, 'Screen chip'), h = scrSel(/^screen rotation$/i, 'Rotation') + c;
    return h && '<section class="glass card">' + h +
      (c ? '<p class="mut">Leave it on Auto' + (txt(/^screen chip found$/i) ? ' (' + esc(txt(/^screen chip found$/i)) + ')' : '') + ' unless the screen is blank or garbled. Changing it restarts the unit.</p>' : '') + '</section>';
  }
  function saveWifi() {
    var jobs = [];
    for (var i = 1; i <= 3; i++) {
      var ne = find(new RegExp('^wi-fi ' + i + ' name$', 'i'), 'text'), pe = find(new RegExp('^wi-fi ' + i + ' password$', 'i'), 'text');
      if (!ne || !pe) continue;
      var nv = (edit['wn' + i] !== undefined ? edit['wn' + i] : (ne.state || '')).trim();
      jobs.push(post('text', ne.name, 'set', '?value=' + encodeURIComponent(nv)));
      if (edit['wp' + i]) jobs.push(post('text', pe.name, 'set', '?value=' + encodeURIComponent(edit['wp' + i])));
    }
    var b = find(/save wi-fi/i, 'button');
    Promise.all(jobs).then(function () { return b && post('button', b.name, 'press'); })
      .then(function () { edit = {}; say('Saved. The unit is restarting.'); })
      .catch(function () { say('Could not save. Check the connection to the unit.'); });
  }

  /* ----------------------------------------------------------------- logs */
  function logLine(raw) {
    var m = String(raw).replace(/\x1b\[[0-9;]*m/g, '').replace(/\s+$/, '');
    if (!m || logPaused) return;
    logs.push(m);
    if (logs.length > 400) logs.shift();
    if (view === 'logs') schedule();
  }
  function logsView() {
    var h = '<header>' + back('settings/diag') + '<div class="hd"><h1>Logs</h1></div><button class="b sm" data-act="logpause">' + (logPaused ? 'Resume' : 'Pause') + '</button>' +
      '<button class="b sm" data-act="logcopy">Copy</button></header><main class="glass logs">';
    if (!logs.length) h += '<p class="mut">Waiting for log lines. They show from when this page opened.</p>';
    logs.forEach(function (l) {
      var lv = (l.match(/\]\[([EWIDV])\]/) || [])[1] || '';
      h += '<div class="ll ' + lv + '">' + esc(l) + '</div>';
    });
    return h + '</main>';
  }

  /* --------------------------------------------------------------- render */
  var ldPress = 0;
  function schedule() { if (!pend) pend = requestAnimationFrame(render); }
  function render() {
    pend = 0;
    var ae = document.activeElement;
    if (ae && (ae.tagName === 'SELECT' || ae.tagName === 'INPUT')) return;   // do not yank an open control
    if (ldPress && Date.now() - ldPress < 1500) return;   // a finger on a button in Step by step or Level, which redraw every second or so
    if (drag && Date.now() - drag.at < 15000) return;   // a finger on the dimmer slider: redrawing would swap it under the finger
    if (view === 'home' && !wizAuto && live && needsSetup()) { wizAuto = true; view = 'setup'; step = 0; }
    if (!isAdmin() && /^(setup|logs|customise|quick)$/.test(view) && auth && auth.set) view = 'settings';
    if (masterWait && masterNow() === masterWait.want) masterDone(masterWait);
    var html = (view === 'setup' ? wizard() : view === 'settings' ? settings() : view === 'logs' ? logsView() : view === 'help' ? helpView() : view === 'history' ? historyView() : view === 'loads' ? loadsView() : view === 'quick' ? quickView() : view === 'steps' ? stepsView() : view === 'level' ? levelView() : view === 'customise' ? custView() : home()) +
      (toast ? '<div class="toast">' + esc(toast) + '</div>' : '');
    root.className = 'v-' + view;
    if (html === root._last) return;
    var y = window.scrollY, m = root.querySelector('main.logs'), top = m ? m.scrollTop : 0;
    root.innerHTML = html; root._last = html;
    if (view === 'level') { cancelAnimationFrame(lvRaf); lvSwing(); }
    trTree(root);
    window.scrollTo(0, y);
    m = root.querySelector('main.logs');
    if (m) m.scrollTop = !logPaused ? m.scrollHeight : top;
  }

  // The dimmer panel's slider: drag up or down anywhere on it. The level is sent when the finger
  // lifts. Setting a level turns a light that is off on at that level. (Switching it on instead
  // brings it back at 100%, as the display does.)
  var drag = null;
  function dimSend(n, v) {
    var e = ents['number/' + n + ' Brightness'];
    if (!e || !linkOk()) { if (!linkOk()) say('Not connected to the display yet. Tap Connect now.'); return; }
    if (!shownOn(n) && isLocked(n)) { sayLocked(); schedule(); return; }
    var was = e.value;
    e.value = v;
    post('number', e.name, 'set', '?value=' + v).catch(function () { e.value = was; schedule(); });   // post() says why; the panel goes back to the real level
    schedule();
  }
  function dragTo(ev) {
    var r = drag.t.getBoundingClientRect();
    drag.v = Math.max(1, Math.min(100, Math.round((r.bottom - ev.clientY) / r.height * 100)));
    drag.t.style.setProperty('--lv', drag.v + '%');
    var o = drag.t.querySelector('b');
    if (o) o.textContent = drag.v + '%';
  }
  document.addEventListener('pointerdown', function (ev) { if (ev.target.closest && ev.target.closest(view === 'level' ? '[data-act]' : '[data-act="ld"],[data-act="lv"]')) ldPress = Date.now(); });
  ['pointerup', 'pointercancel'].forEach(function (e) { document.addEventListener(e, function () { if (ldPress) setTimeout(function () { ldPress = 0; schedule(); }, 50); }); });
  document.addEventListener('pointerdown', function (ev) {
    var t = ev.target.closest('.vsl');
    if (!t) return;
    if (level() < 2) { say('View only. Sign in to switch things.'); return; }
    drag = { t: t, id: ev.pointerId, v: null, at: Date.now() };
    try { t.setPointerCapture(ev.pointerId); } catch (e) {}
    dragTo(ev);
  });
  document.addEventListener('pointermove', function (ev) { if (drag && ev.pointerId === drag.id) dragTo(ev); });
  function dragEnd(ev) {
    if (!drag || ev.pointerId !== drag.id) return;
    var d = drag; drag = null;
    if (d.v !== null) dimSend(d.t.getAttribute('data-n'), d.v);
    else schedule();
  }
  document.addEventListener('pointerup', dragEnd);
  document.addEventListener('pointercancel', dragEnd);

  document.addEventListener('click', function (ev) {
    var b = ev.target.closest('[data-act]');
    if (tipOpen && !(b && b.getAttribute('data-act') === 'tip')) { tipOpen = ''; schedule(); }
    if (!b || b.tagName === 'SELECT' || b.disabled) return;
    var a = b.getAttribute('data-act'), n = b.getAttribute('data-n');
    if (/^(tip|ldpick|ldchip|lv)$/.test(a) && (document.activeElement || {}).tagName === 'INPUT') document.activeElement.blur();   // the page isn't redrawn while a box has the keyboard
    if (a === 'view') { masterWarn = ''; if (n !== 'customise') cust = null; location.hash = n === 'home' ? '' : n; view = viewFromHash(); window.scrollTo(0, 0); }
    else if (a === 'wifisave') saveWifi();
    else if (a === 'vpnsave') {
      var k = find(/vpn auth key override/i, 'text'), v = (edit.vpnkey || '').trim();
      if (!k || !v) say('Paste an auth key first.');
      else if (v.length > 128) say(/--TL/.test(v) ? 'This key is signed for Tailnet Lock, which the unit doesn\'t support. The key was not saved.' : 'That is too long for a Tailscale auth key. The key was not saved.');   // the unit's limit
      else if (keyDoubt(v) && !confirm(keyDoubt(v))) return;
      else post('text', k.name, 'set', '?value=' + encodeURIComponent(v)).then(function () {
        edit.vpnkey = ''; var r = find(/vpn reconnect/i, 'button');
        return r && post('button', r.name, 'press');
      }).then(function () { say('Key saved. Connecting to Tailscale...'); });
    }
    else if (a === 'haadd') {
      // Until Home Assistant has set its key, the unit only listens for it after this restart.
      var hb = find(/^add to home assistant$/i, 'button');
      if (hb && confirm('Restart the unit so Home Assistant can add it? Add it in Home Assistant within an hour.'))
        post('button', hb.name, 'press').then(function () { say('Restarting. Add it in Home Assistant within an hour.'); });
    }
    else if (a === 'restart') {
      var rb = find(/^restart$/i, 'button');
      if (rb && confirm('Restart the unit? The page is back in about 30 seconds.'))
        post('button', rb.name, 'press').then(function () { say('Restarting. Back in about 30 seconds.'); });
    }
    else if (a === 'vpnreconnect') {
      var r2 = find(/vpn reconnect/i, 'button');
      if (r2 && confirm(worded('Reconnect remote access? Phones away from the {van} drop off until it is back.', 'Reconnect remote access? Phones away from {name} drop off until it is back.')))
        post('button', r2.name, 'press').then(function () { say('Reconnecting remote access...'); }).catch(function () {});
    }
    else if (a === 'settz') setTz().then(function () { say('Timezone set to this device\'s.'); }).catch(function () {});
    else if (a === 'scrshow') { var sb = find(/^screen show address$/i, 'button'); if (sb) post('button', sb.name, 'press').then(function () { say('The screen shows the address.'); }); }
    else if (a === 'vpntoggle') { var e2 = find(/^vpn enabled$/i, 'switch'); if (e2) post('switch', e2.name, 'toggle'); }
    else if (a === 'autoupd') { var e4 = find(/^install updates automatically$/i, 'switch'); if (e4) setAutoUpd(e4.name, !isOn(e4)); }
    else if (a === 'vpnlog') { var e3 = find(/^vpn detailed log$/i, 'switch'); if (e3) post('switch', e3.name, 'toggle'); }
    else if (a === 'logpause') logPaused = !logPaused;
    else if (a === 'crashon') loadCrash('on', 'Crash report on.');
    else if (a === 'crashoff') loadCrash('off', 'Crash report off.');
    else if (a === 'crashclear') loadCrash('clear', 'Diagnostics cleared.');
    else if (a === 'crashcopy') {
      (crash ? copyText(crashText()) : Promise.reject()).then(function () { say('Diagnostics copied.'); },
        function () { say('Copy is blocked on this connection. Select the text and copy it instead.'); });
    }
    else if (a === 'logcopy') {
      var t = logs.join('\n');
      copyText(t).then(function () { say('Logs copied.'); },
        function () { say('Copy is blocked on this connection. Select the text and copy it instead.'); });
    }
    else if (a === 'sw' && level() < 2) say('View only. Sign in to switch things.');
    else if (a === 'sw') {
      if (!linkOk()) say('Not connected to the display yet. Tap Connect now.');
      else if (pressing[n]) return;   // still switching
      else if (!shownOn(n) && isLocked(n)) sayLocked();
      else if (CONFIRM_OFF.test(n + ' ' + (b.textContent || '')) && shownOn(n)) ask = n;
      else press(n, !shownOn(n));
    }
    else if (a === 'dimopen') { if (linkOk() && !shownOn(n) && isLocked(n)) sayLocked(); else dimFor = n; }
    else if (a === 'dimclose') dimFor = null;
    else if (a === 'dimset') { if (level() < 2) say('View only. Sign in to switch things.'); else if (dimFor) dimSend(dimFor, +n); }
    else if (a === 'cancel') ask = null;
    else if (a === 'confirm') { if (ask === MASTER) masterSend('off'); else press(ask, false); ask = null; }
    else if (a === 'loadsopen') {
      loadsOpen = !loadsOpen;
      try { localStorage.cvLoads = loadsOpen ? '1' : '0'; } catch (e) {}
    }
    else if (a === 'lv') lvClick(n);
    else if (a === 'acopen') { acOpen = true; dimFor = null; }
    else if (a === 'acclose') acOpen = false;
    else if (a === 'acset' && level() < 2) say('View only. Sign in to switch things.');
    else if (a === 'acset') {
      var acK = n.slice(0, n.indexOf('=')), acV = n.slice(n.indexOf('=') + 1);
      var acE = find(/^air conditioner$/i, 'climate');
      // The page greys out what the unit would refuse: if it refuses anyway, say why.
      if (acE) post('climate', acE.name, 'set', '?' + acK + '=' + encodeURIComponent(acV)).then(function () {
        var resend = b.classList.contains('acre');
        setTimeout(function () { var s = txt(/^aircon last sent$/i); if (/^not sent/i.test(s)) say(s); else if (resend) say('Sent'); }, 800);
      }).catch(function () {});
    }
    else if (a === 'acenable') {
      var en = find(/^air conditioner control$/i, 'switch');
      if (en) {
        var was = en.state;
        en.state = n === 'on' ? 'ON' : 'OFF'; en.value = n === 'on';
        // Refused (the admin sign-in timed out): put the choice back as the unit still has it.
        post('switch', en.name, n === 'on' ? 'turn_on' : 'turn_off').catch(function () { en.state = was; en.value = was === 'ON'; root._last = ''; schedule(); });
      }
    }
    else if (a === 'loadsshow') {
      var sl = find(/^show load split$/i, 'switch');
      if (sl) { sl.state = n === 'on' ? 'ON' : 'OFF'; sl.value = n === 'on'; post('switch', sl.name, n === 'on' ? 'turn_on' : 'turn_off'); }
    }
    else if (a === 'ld') { ldTap(n, b); if (b.disabled) return; }
    else if (a === 'tip') { tipOpen = tipOpen === n ? '' : n; schedule(); return; }
    else if (a === 'ldgo') { ldReady = false; if (ld && ld.refused) ld.refused = ''; location.hash = 'steps'; window.scrollTo(0, 0); loadLoads(); }
    else if (a === 'ldpick') {
      var nm = n.slice(1), at = ldOwn.indexOf(nm);
      if (n.charAt(0) !== '~') ldAdd[n] = !ldAdd[n];
      else if (at >= 0) ldOwn.splice(at, 1);
      else ldOwn.push(nm);
    }
    else if (a === 'lditem') { ldItem = n; location.hash = 'settings/load'; window.scrollTo(0, 0); }
    else if (a === 'ldhand') ldAct('item', ldForm('text', n));
    else if (a === 'ldkeep') ldAct('keep', '&out=' + n, 'Kept.');
    else if (a === 'lduse') ldAct('use', '&out=' + n, 'Changed.');
    else if (a === 'ldname') { if (confirm('Remove this name?')) ldAct('unname', ldForm('text', n)); }
    else if (a === 'ldchip') ldNames[n] = !ldNames[n];
    else if (a === 'loadsrelearn') {
      var rl = find(/^relearn loads$/i, 'button');
      if (rl && confirm('Forget what Openarc learned by itself? What you measured stays.'))
        post('button', rl.name, 'press').then(function () { say('Learning again.'); });
    }
    else if (a === 'checknow') {
      var c = find(/check now/i, 'button');
      if (c) post('button', c.name, 'press').then(function () { say('Connecting to the display...'); });
    }
    else if (a === 'pair') {
      var p = find(/pair now/i, 'button');
      if (p) post('button', p.name, 'press').then(function () { say('Pairing for 60 seconds. Type the code shown on the display.'); });
    }
    else if (a === 'usefound') {
      var mac = find(/display mac/i, 'text'), mm = (txt(/display found/i).match(/([0-9A-F]{2}:){5}[0-9A-F]{2}/i) || [])[0];
      if (mac && mm) post('text', mac.name, 'set', '?value=' + encodeURIComponent(mm)).then(function () { say('Display saved.'); });
    }
    else if (a === 'lang') {
      langPick = b.getAttribute('data-n') || '';
      try { if (langPick) localStorage.setItem('openarc.lang', langPick); else localStorage.removeItem('openarc.lang'); } catch (e) {}
      pickLang(); root._last = ''; applyLook(); schedule();
    }
    else if (a === 'theme' || a === 'tone') {
      var s = find(a === 'theme' ? /^page theme$/i : /^page mode$/i, 'select');
      if (s) { s.state = n; applyLook(); post('select', s.name, 'set', '?option=' + encodeURIComponent(n)); }
    }
    else if (a === 'ttlsave') {
      var te = find(/^page title$/i, 'text'), tv = (edit.ttl !== undefined ? edit.ttl : (te || {}).state || '').trim() || defTitle();
      if (te) post('text', te.name, 'set', '?value=' + encodeURIComponent(tv)).then(function () { edit.ttl = undefined; say('Title saved.'); });
    }
    else if (a === 'wiznext' || a === 'wiznext2') {
      if (step === 0 && edit.ttl !== undefined) {
        var tt = find(/^page title$/i, 'text');
        if (tt) post('text', tt.name, 'set', '?value=' + encodeURIComponent(edit.ttl.trim() || defTitle()));
        edit.ttl = undefined;
      }
      if (step === 1) {   // pairing needs the unit to stay connected
        var md0 = find(/connection$/i, 'select');
        if (md0 && md0.state !== 'Always on') post('select', md0.name, 'set', '?option=' + encodeURIComponent('Always on'));
      }
      step = Math.min(step + 1, STEPS.length - 1); window.scrollTo(0, 0);
    }
    else if (a === 'wizback') { step = Math.max(0, step - 1); window.scrollTo(0, 0); }
    else if (a === 'wizmode') { var md = find(/connection$/i, 'select'); if (md) { md.state = n; post('select', md.name, 'set', '?option=' + encodeURIComponent(n)); } }
    else if (a === 'wizdone' || a === 'wizskip' || a === 'wizlater') {
      if (a === 'wizlater') laterNow = true;
      if (a === 'wizskip') try { localStorage.cvSetupSkipped = '1'; } catch (e) {}
      view = 'home'; location.hash = ''; window.scrollTo(0, 0);
    }
    else if (a === 'pwsave') savePw();
    else if (a === 'upd') { var ue = updInfo().e; if (ue && confirm('Install version ' + updInfo().latest + ' now? The unit restarts when it is done.')) { ue.state = 'INSTALLING'; post('update', ue.name, 'install'); } }
    else if (a === 'updcheck') { var cb = find(/check for update/i, 'button'); if (cb) post('button', cb.name, 'press').then(function () { say('Checking for updates...'); }); }
    else if (a === 'codesnew') { accOpen = null; var cp = edit.pwcd; edit.pwcd = undefined; makeCodes(auth && auth.recovered ? '' : cp); }
    else if (a === 'codedone') codes = null;
    else if (a === 'codecopy') {
      var ct = (codes || []).join('\n');
      copyText(ct).then(function () { say('Codes copied.'); },
        function () { say('Copy is blocked on this connection. Write them down instead.'); });
    }
    else if (a === 'adminin') {
      var pw = edit.adm || '';
      if (!pw) say('Type the admin password.');
      else authPost('/auth/login', (/^[a-z0-9]{5}-[a-z0-9]{5}$/i.test(pw.trim()) ? 'code=' : 'password=') + encodeURIComponent(pw.trim()) + '&keep=1').then(function (j) {
        edit.adm = undefined; signInChanged();
        say(j.recovered ? 'Signed in with a backup code. Set a new admin password now.' : j.admin ? 'Signed in as admin.' : 'That is the access password. Settings need the admin password.');
        return loadAuth();
      }, function (e) { say(e.message); });
    }
    else if (a === 'accopen') accOpen = accOpen === n ? null : n;
    else if (a === 'guest') authPost('/auth/guest', 'mode=' + n).then(loadAuth, function (e) { say(e.message); });
    else if (a === 'accsave') {
      var a1 = edit.ac1 || '';
      if (a1.length < 6) say('Use at least 6 characters.');
      else if (a1 !== (edit.ac2 || '')) say('The two passwords are different.');
      else authPost('/auth/access', 'new=' + encodeURIComponent(a1)).then(function () { edit.ac1 = edit.ac2 = undefined; accOpen = null; say('Access password saved.'); return loadAuth(); }, function (e) { say(e.message); });
    }
    else if (a === 'accclear') authPost('/auth/access', 'new=').then(function () { accOpen = null; say('Access password turned off.'); return loadAuth(); }, function (e) { say(e.message); });
    else if (a === 'kioskadd') authPost('/auth/kiosk', 'name=' + encodeURIComponent((edit.kname || '').trim())).then(function () {
      edit.kname = undefined; accOpen = null; say('This device is now a kiosk.'); view = 'home'; location.hash = ''; return loadAuth();
    }, function (e) { say(e.message); });
    else if (a === 'pairstart') authPost('/auth/pair_start').then(function (j) { pairLink = j; return loadPair(); }, function (e) { say(e.message); });
    else if (a === 'pairstop') authPost('/auth/pair_stop').then(function () { pairLink = null; return loadPair(); }, function (e) { say(e.message); });
    else if (a === 'pairyes') authPost('/auth/pair_approve', 'id=' + encodeURIComponent(n)).then(function () { pairLink = null; say('Phone paired.'); return loadPair(); }, function (e) { say(e.message); return loadPair(); });
    else if (a === 'pairno') authPost('/auth/pair_reject', 'id=' + encodeURIComponent(n)).then(function () { say('Request turned down.'); return loadPair(); }, function (e) { say(e.message); return loadPair(); });
    else if (a === 'phonedel') { if (confirm('Remove this phone? It stops connecting straight away.')) authPost('/auth/phone_remove', 'id=' + n).then(function () { say('Phone removed.'); return loadPair(); }, function (e) { say(e.message); }); }
    else if (a === 'phonemaster') {
      var mv = b.getAttribute('data-v');
      var mk = phoneMark(n);
      if (mv !== 'on') phoneMaster(n, mv);
      else if (!masterOk && !masterLook().shown) { masterWarn = 'phone'; masterYes = false; masterPhone = mk; }
      else if (confirm('Allow master power on this phone?\n\nIt can then turn off everything on the Master Switch, which can include the fridge, from anywhere.'))
        phoneAllow(mk);
    }
    else if (a === 'pairresetgo') authPost('/auth/pair_reset').then(function () { accOpen = null; pairLink = null; say('Remote access reset. Pair your phones again.'); return loadPair(); }, function (e) { say(e.message); });
    else if (a === 'kioskdel') authPost('/auth/kiosk_remove', 'id=' + n).then(function () { say('Kiosk removed.'); return loadAuth(); }, function (e) { say(e.message); });
    else if (a === 'signout') authPost('/auth/logout').then(function () { signInChanged(); location.replace('/'); });
    else if (a === 'signoutall') authPost('/auth/signout_all').then(function () { say('Other devices signed out. Kiosks stay signed in.'); });
    else if (a === 'advsw') adv[n] = b.getAttribute('data-v');
    else if (a === 'advkeep') {
      var kk = b.getAttribute('data-k'), cur = advVal(['keep', 'Storage Keep On']), ks = cur ? cur.split(' ') : [];
      ks = ks.indexOf(kk) >= 0 ? ks.filter(function (x) { return x !== kk; }) : ks.concat([kk]);
      adv['keep/Storage Keep On'] = keepKeys(ks.join(' '));
    }
    else if (a === 'advapply') advApply(n);
    else if (a === 'master') {
      if (!(auth && auth.master)) say('Sign in as admin to switch master power.');
      else if (masterWait) return;   // still switching
      else if (!linkOk()) say('Not connected to the display yet. Tap Connect now.');
      else if (masterNow() === 'On') ask = MASTER;
      else masterSend('on');
    }
    else if (a === 'masteryes') masterYes = !masterYes;
    else if (a === 'masterno') masterWarn = '';
    else if (a === 'mastershow') { if (n === 'off') masterSave(false); else { masterWarn = 'save'; masterYes = false; } }
    else if (a === 'masterok') {
      if (!masterYes) return;
      masterOk = true;
      if (masterWarn === 'phone') phoneAllow(masterPhone);
      else if (masterWarn === 'save') masterSave(true);
      else if (cust && cust.master) cust.master.s = true;
      masterWarn = '';
    }
    else if (a === 'wizagain') { step = 0; view = 'setup'; location.hash = 'setup'; window.scrollTo(0, 0); }
    else if (a === 'pick') pickFor = n;
    else if (a === 'pickclose') pickFor = null;
    else if (a === 'icon') { if (cust && pickFor) cust[pickFor].i = n; pickFor = null; }
    else if (a === 'vis') { if (cust && cust[n]) { if (n === 'master' && !cust[n].s) { masterWarn = 'cust'; masterYes = false; } else cust[n].s = !cust[n].s; } }
    else if (a === 'dimtog') { if (cust && cust[n]) cust[n].d = !cust[n].d; }
    else if (a === 'grptog') { if (cust && cust[n]) cust[n].g = !cust[n].g; }
    else if (a === 'opttog') { if (cust && cust[n]) cust[n].o = !cust[n].o; }
    else if (a === 'hpick') { var hc = b.getAttribute('data-c'), hi2 = +b.getAttribute('data-i'); hsel[hc] = hsel[hc] === hi2 ? undefined : hi2; render(); }
    else if (a === 'tmove') {
      var ti = custTanks.indexOf(n), tj = ti + (+b.getAttribute('data-d'));
      if (ti >= 0 && tj >= 0 && tj < custTanks.length) { custTanks[ti] = custTanks[tj]; custTanks[tj] = n; custMoved = true; }
    }
    else if (a === 'custsave') saveCust();
    else if (a === 'tpluse') {
      var tm = (tpls || []).filter(function (x) { return (x.id || x.name) === n; })[0];
      if (tm) confirmTemplate(tm);
    }
    else if (a === 'tplnone') { if (confirm('Use the names from RedVision?\n\nThis clears names, icons and hidden switches changed on this page.' + (custDirty() ? '\n\n' + unsavedNote().trim() : ''))) noTemplate(); }
    else if (a === 'tplload') filePicker().click();
    else if (a === 'tplkeep') { setUndo(null); say('Kept.'); }
    else if (a === 'tplundo') undoTemplate();
    else if (a === 'tplbrand') tplOpenB[n] = !tplOpenB[n];
    else if (a === 'tplall') { if (n === 'cust') custTplAll = true; else wizTplAll = true; }
    else if (a === 'tplsave') { if (custDirty()) say('Save your changes first, then save as a file.'); else exportTemplate(); }
    else if (a === 'custreset') { if (cust) Object.keys(cust).forEach(function (k) { var c = cust[k]; c.n = c.auto; c.i = c.ai || c.i; c.s = !(c.fixed || c.uo || c.o); });
      if (cust) { custTanks.sort(function (x, y) { var p = cust[x], q = cust[y];
        return tankCmp({ name: p.auto, grey: /grey|gray|black/i.test(p.auto + ' ' + p.cfg), cfg: p.cfg }, { name: q.auto, grey: /grey|gray|black/i.test(q.auto + ' ' + q.cfg), cfg: q.cfg }); }); custMoved = 'clear'; }
      say('Reset. Tap Save to keep it.'); }
    else if (a === 'readnames') {
      var rn = find(/read switch names/i, 'button');
      if (!linkOk()) say('Connect to the display first.');
      else if (rn) post('button', rn.name, 'press').then(function () { namesAt = Date.now(); setTimeout(schedule, 46000); cust = null; say('Reading names. This takes about half a minute.'); });
    }
    root._last = ''; schedule();
  });
  document.addEventListener('change', function (ev) {
    var t = ev.target;
    if (t.getAttribute('data-act') === 'sel' && /^fitted in$/i.test(t.getAttribute('data-n'))) setFitted(t.value);
    if (t.getAttribute('data-act') === 'sel')
      post('select', t.getAttribute('data-n'), 'set', '?option=' + encodeURIComponent(t.value));
    var lk = t.getAttribute('data-ld');
    if (lk === 'power' || lk === 'wifi') {
      if (lk === 'power') ldPower = t.value; else ldWifi = t.value;
      if (t.value && t.value !== 'none') ldPick[t.value] = 'k';
      if (t.value) ldAct('feeds', ldForm('out', t.value === 'none' ? '' : t.value) + ldForm('val', lk));
    } else if (lk === 'heath' || lk === 'heatw') {
      var hw = ldHeat === null ? ld.heating || '' : ldHeat, hk = lk.charAt(4);
      ldHeat = ['h', 'w'].filter(function (c) { return c === hk ? t.value === 'y' : hw.indexOf(c) >= 0; }).join('');
      authPost('/auth/loads', 'do=heating' + ldForm('val', ldHeat || 'none')).then(function () { loadLoads(); }, function (e) { ldHeat = null; ldRedraw(); say(e.message); if (e.status === 401 || e.status === 403) loadAuth(); });
    } else if (lk === 'pump') {
      ldPump = t.value;
      if (ldPump) ldAct('pumps', ldForm('val', ldPump));
    } else if (lk && t.value) { ldPick[lk] = t.value; ldAct('choice', ldForm('out', lk) + ldForm('val', t.value)); }
    if (t.getAttribute('data-adv')) adv[t.getAttribute('data-adv')] = t.value;
    if (t.getAttribute('data-lv')) lvSize(t);
    if (t.getAttribute('data-act') === 'numsel')
      post('number', t.getAttribute('data-n'), 'set', '?value=' + encodeURIComponent(t.value));
    if (t.getAttribute('data-act') === 'swsel')
      post('switch', t.getAttribute('data-n'), t.value === 'on' ? 'turn_on' : 'turn_off');
    if (t.tagName === 'SELECT') t.blur();
    root._last = ''; schedule();
  });
  document.addEventListener('input', function (ev) {
    var t = ev.target, key = t.getAttribute('data-key');
    if (key && cust && cust[key]) { cust[key].n = t.value; return; }
    if (t.getAttribute('data-adv')) { adv[t.getAttribute('data-adv')] = t.value; return; }
    if (t.id === 'tplq') { tplQ = t.value; filterTpl(); return; }
    if (/^w[np][123]$|^vpnkey$|^ttl$|^pw(c|n|n2|cd)$|^adm$|^ac[12]$|^kname$|^ld(add|item|own)$/.test(t.id)) { edit[t.id] = t.value; return; }
    if (t.id !== 'code') return;
    codeVal = t.value.replace(/\D/g, '').slice(0, 6);
    if (codeVal.length === 6) {   // the display only waits a few seconds: send on the sixth digit
      var c = find(/pairing code/i, 'number'), v = codeVal;
      codeVal = ''; t.blur();
      if (c) post('number', c.name, 'set', '?value=' + parseInt(v, 10)).then(function () { say('Code sent.'); });
    }
  });
  // Leaving a field redraws, since render() waits while one has focus. Leaving a button or a link must
  // not: the redraw would drop the focus that the Tab key has just moved.
  document.addEventListener('focusout', function (ev) { if (/^(SELECT|INPUT)$/.test(ev.target.tagName)) setTimeout(function () { root._last = ''; schedule(); }, 0); });
  window.addEventListener('hashchange', function () {
    view = viewFromHash(); acOpen = false; masterWarn = ''; if (view !== 'customise') cust = null; if (view === 'settings') loadAuth(); root._last = ''; schedule();
  });
  if (dark && dark.addEventListener) dark.addEventListener('change', applyLook);

  /* ---------------------------------------------------------------- style */
  // Each theme: two backdrop colours, the light, the accent, and the "on" glow, in light and dark.
  var PAL = {
    spring: { l: ['#eef5ea', '#f8eaf0', '#ffffff', '#4f8f3a', '#dcefd2'], d: ['#13200f', '#26141c', '#6fbf5a', '#8bd37a', '#1f3a17'] },
    summer: { l: ['#fdf3df', '#e2f1f8', '#fff7dd', '#d98a1f', '#fbe4bb'], d: ['#211a0c', '#0b1d26', '#f0b050', '#f3b862', '#3d2c0c'] },
    autumn: { l: ['#f6ece2', '#efe0d2', '#fff2e0', '#b5602b', '#f2d8c3'], d: ['#1e1611', '#2a1c14', '#d98b4b', '#e39a62', '#3f2717'] },
    winter: { l: ['#ebf1f8', '#f4f5f9', '#ffffff', '#3d7fc0', '#d6e6f6'], d: ['#0d141e', '#171b26', '#7fb2e6', '#8dbcec', '#18304b'] }
  };
  function palCss() {
    var s = '';
    Object.keys(PAL).forEach(function (k) {
      ['l', 'd'].forEach(function (t) {
        var p = PAL[k][t], dk = t === 'd';
        s += '[data-theme=' + k + '][data-tone=' + (dk ? 'dark' : 'light') + ']{--b1:' + p[0] + ';--b2:' + p[1] + ';--lt:' + p[2] + ';--acc:' + p[3] + ';--onbg:' + p[4] +
          (dk ? ';--tx:#f4efe9;--mut:rgba(244,239,233,.62);--glass:rgba(255,255,255,.07);--edge:rgba(255,255,255,.12);--hi:rgba(255,255,255,.10);--sh:0 10px 30px rgba(0,0,0,.35);--field:rgba(0,0,0,.25);--warn:#f29b8f;--tip:#453c35;--tipt:#f4efe9;--wbg:rgba(160,40,30,.28)'
            : ';--tx:#241d18;--mut:rgba(36,29,24,.58);--glass:rgba(255,255,255,.55);--edge:rgba(255,255,255,.75);--hi:rgba(255,255,255,.9);--sh:0 10px 30px rgba(60,40,20,.10);--field:rgba(255,255,255,.7);--warn:#b3372a;--tip:#2b241f;--tipt:#fff;--wbg:rgba(220,90,70,.14)') + '}';
      });
    });
    return s;
  }
  // Solar gold, mains violet, car teal: the same in every theme and in the Openarc Remote app.
  // [fill, words and icons, outline], light then dark. A pill's tint is the fill, mostly see-through. Gold is pale on a light card, so it has an outline.
  var SRC = { solar: [['#ffd60a', '#6e4a00', '#8a6100'], ['#ffe94a', '#ffe98f']], mains: [['#7a55db', '#5b38b5'], ['#a78bf5', '#ddd3fe']],
    car: [['#0f9c8f', '#07635b'], ['#45cdbf', '#a6f2ea']] };
  function srcCss() {
    var s = '';
    for (var k in SRC) SRC[k].forEach(function (c, dk) {
      var n = parseInt(c[0].slice(1), 16), tint = 'rgba(' + [n >> 16, n >> 8 & 255, n & 255, dk ? 0.16 : 0.18].join() + ')';
      s += '[data-tone=' + (dk ? 'dark' : 'light') + '] .src-' + k + '{--sf:' + c[0] + ';--sc:' + tint + ';--si:' + c[1] + ';--so:' + (c[2] || 'transparent') + '}';
    });
    return s;
  }
  var CSS = palCss() + srcCss() +
    '*{box-sizing:border-box;-webkit-tap-highlight-color:transparent}' +
    'html{background:var(--b1)}body{margin:0;min-height:100vh;color:var(--tx);font:16px/1.4 -apple-system,BlinkMacSystemFont,"SF Pro Text","Segoe UI",Roboto,sans-serif;' +
    'background:linear-gradient(160deg,var(--b1),var(--b2));background-attachment:fixed;transition:background .4s}' +
    // the one moving light
    'body:before{content:"";position:fixed;width:80vmax;height:80vmax;left:-20vmax;top:-30vmax;border-radius:50%;pointer-events:none;z-index:0;' +
    'background:radial-gradient(circle,var(--lt) 0,transparent 60%);opacity:.55;animation:drift 38s ease-in-out infinite alternate}' +
    '@keyframes drift{0%{transform:translate(0,0)}50%{transform:translate(45vw,35vh)}100%{transform:translate(15vw,70vh)}}' +
    '@media(prefers-reduced-motion:reduce){body:before,.tile.busy .bub{animation:none}}' +
    '#app{position:relative;z-index:1;max-width:620px;margin:0 auto;padding:0 16px 32px}' +
    'button,select,input{font:inherit;color:inherit}button{cursor:pointer}' +
    '.glass{background:var(--glass);border:1px solid var(--edge);box-shadow:var(--sh),inset 0 1px 0 var(--hi);-webkit-backdrop-filter:blur(22px) saturate(1.5);backdrop-filter:blur(22px) saturate(1.5)}' +
    '@media(prefers-reduced-transparency:reduce){.glass{-webkit-backdrop-filter:none;backdrop-filter:none;background:var(--b2)}}' +
    'header{display:flex;align-items:center;gap:12px;padding:22px 0 14px}.hd{flex:1;min-width:0}' +
    'h1{margin:0;font-size:30px;font-weight:700;letter-spacing:-.02em;white-space:nowrap;overflow:hidden;text-overflow:ellipsis}' +
    '.chip{display:inline-flex;align-items:center;gap:6px;font-size:12px;color:var(--mut);margin-top:4px}.chip i{width:8px;height:8px;border-radius:50%;background:var(--warn)}.chip.ok i{background:#4caf50;box-shadow:0 0 8px #4caf50}' +
    '.orb{width:44px;height:44px;border-radius:50%;border:1px solid var(--edge);background:var(--glass);display:grid;place-items:center;color:var(--tx);flex:none;' +
    '-webkit-backdrop-filter:blur(22px);backdrop-filter:blur(22px);box-shadow:var(--sh),inset 0 1px 0 var(--hi)}.orb.sm{width:36px;height:36px;box-shadow:none}.orb.sel{background:var(--acc);border-color:transparent;color:#fff}' +
    '.caps{display:flex;flex-wrap:wrap;gap:8px;margin-bottom:14px}button.cap{font:inherit;color:var(--acc);cursor:pointer}.card.hi{border-color:var(--acc);box-shadow:0 0 0 2px var(--acc)}' +
    '.cap{display:inline-flex;align-items:center;gap:6px;padding:7px 12px;border-radius:99px;font-size:13px;background:var(--glass);border:1px solid var(--edge);' +
    '-webkit-backdrop-filter:blur(18px);backdrop-filter:blur(18px)}.cap.on{color:var(--acc)}.cap[class*=src-]{color:var(--si);background:linear-gradient(var(--sc),var(--sc)),var(--glass)}.cap.warn{color:var(--warn);background:var(--wbg)}' +
    '.bat{display:flex;align-items:center;gap:18px;border-radius:28px;padding:18px}' +
    '.rw{position:relative;width:120px;height:120px;flex:none}.ring{width:120px;height:120px;transform:rotate(-90deg)}' +
    '.ring circle{fill:none;stroke-width:11;stroke-linecap:round}.rt{stroke:var(--edge)}.rv{stroke:var(--acc);transition:stroke-dasharray .6s}.rv.low{stroke:var(--warn)}' +
    '.rl{position:absolute;inset:0;display:grid;place-content:center;text-align:center}.rl b{font-size:32px;font-weight:700;line-height:1}.rl small{font-size:16px}.rl span{font-size:12px;color:var(--mut)}' +
    '.kv{flex:1;display:grid;grid-template-columns:1fr 1fr;gap:12px 10px}.kv b{display:block;font-size:18px;font-weight:600}.kv span{font-size:12px;color:var(--mut)}' +
    'h2{display:flex;justify-content:space-between;align-items:baseline;margin:26px 4px 10px;font-size:15px;font-weight:600;color:var(--mut);letter-spacing:.01em}h2 span{font-weight:500;font-size:13px;color:var(--acc)}' +
    '.grid{display:grid;grid-template-columns:repeat(3,1fr);gap:10px}@media(min-width:560px){.grid{grid-template-columns:repeat(4,1fr)}}' +
    '.tile{border-radius:22px;padding:14px 12px;display:flex;flex-direction:column;align-items:flex-start;gap:6px;text-align:left;min-height:112px;transition:transform .15s,background .3s}' +
    '.tile .nm{font-size:14px;font-weight:600;line-height:1.2}.tile small{font-size:12px;color:var(--mut);display:flex;align-items:center;gap:4px;margin-top:auto}' +
    '.bub{width:40px;height:40px;border-radius:50%;display:grid;place-items:center;background:var(--field);border:1px solid var(--edge);color:var(--mut);flex:none;transition:all .3s}' +
    '.tile.busy .bub{animation:pulse 1s infinite}.tile.on{background:var(--onbg)}.tile.dim .bub{cursor:pointer}.dimmer p{text-align:center;font-weight:600}.vsl{width:120px;height:min(320px,45vh);margin:14px auto;border-radius:30px;border:1px solid var(--edge);touch-action:none;cursor:ns-resize;display:flex;align-items:flex-end;justify-content:center;padding-bottom:16px;box-sizing:border-box;background:var(--field) linear-gradient(0deg,color-mix(in srgb,var(--mut) 40%,transparent) var(--lv),transparent var(--lv))}.vsl.on{background-image:linear-gradient(0deg,var(--acc) var(--lv),transparent var(--lv))}.vsl b{font-size:22px;pointer-events:none}.vsl.on b{color:#fff}.dimmer .pre .b{flex:1}.tile.on .bub{background:var(--acc);border-color:transparent;color:#fff;box-shadow:0 0 18px var(--acc)}.tile.on small{color:var(--acc)}' +
    '.tile.lkd .bub,.tile.lkd .nm{opacity:.7}.tile small svg{flex:none}.tile.lkd small{line-height:1.25}.asks{display:inline-flex}' +
    '.tile:active{transform:scale(.96)}.sw.all{grid-column:1/-1;flex-direction:row;align-items:center;min-height:70px;gap:14px}.sw.all small{margin:0 0 0 auto}' +
    '.tanks{display:grid;grid-template-columns:repeat(4,1fr);gap:10px}' +
    '.tk{border-radius:22px;padding:14px 8px;text-align:center}' +
    '.lvl{height:84px;width:38px;margin:0 auto 8px;border-radius:19px;background:var(--field);border:1px solid var(--edge);position:relative;overflow:hidden}' +
    '.lvl i{position:absolute;left:0;right:0;bottom:0;background:linear-gradient(180deg,#5aa9e6,#2f7fc4);transition:height .6s}.tk.grey .lvl i{background:linear-gradient(180deg,#a7a39c,#77736c)}.tk.warn .lvl i{background:linear-gradient(180deg,#ef8d7f,var(--warn))}' +
    '.tk b{display:block;font-size:17px}.tk span{font-size:12px;color:var(--mut)}' +
    '.note{margin-top:14px;padding:12px 14px;border-radius:18px;background:var(--wbg);color:var(--warn);font-size:14px}' +
    '.tchk{margin:0 0 14px}.tchk .row{margin-top:10px}.tbr{margin-top:16px}[hidden]{display:none!important}' +
    '.tbh{display:flex;width:100%;justify-content:space-between;align-items:center;gap:10px;margin-top:8px;padding:13px 14px;border-radius:16px;background:var(--field);border:1px solid var(--edge);color:inherit;font:inherit;text-align:left;cursor:pointer}' +
    '.tbh span{opacity:.6;font-size:14px;margin-left:auto}.tbh:after{content:"\\203A";font-size:22px;line-height:1;opacity:.5;transition:transform .2s}.tbh.open:after{transform:rotate(90deg)}.tbl{padding-left:10px}#tplq{width:100%;margin:4px 0 6px}' +
    '.lnk{border:0;background:none;color:inherit;text-decoration:underline;padding:0}' +
    '.tick{display:inline-block;width:20px;height:20px;line-height:18px;margin-right:8px;border:1px solid var(--mut);border-radius:6px;font-size:13px;vertical-align:-3px}.tick.on{background:var(--acc);border-color:transparent;color:#fff}' +
    '.scrim{position:fixed;inset:0;background:rgba(0,0,0,.25);z-index:4}' +
    '.sheet{position:fixed;left:12px;right:12px;bottom:12px;max-width:596px;margin:0 auto;border-radius:28px;padding:20px;z-index:5;max-height:75vh;overflow:auto}' +
    '.sheet p{margin:0 0 14px;font-size:17px;font-weight:600;text-align:center}.sheet p.mut{font-size:15px;font-weight:400}.row{display:flex;gap:10px;align-items:center}.row>*{flex:1}.acr{display:flex;align-items:center;justify-content:space-between;gap:12px;padding:12px 0 2px;border-top:1px solid var(--edge);margin-top:12px}.acr>div{display:flex;flex-direction:column;gap:2px}.acr b{font-size:15px;font-weight:600}.acr span{color:var(--mut);font-size:14px}.acr.sub{border:0;padding:4px 0 0 12px;margin-top:4px}.acr.sub span{color:inherit;font-size:15px}.b.sm{margin:0;padding:8px 14px;flex:0 0 auto}.af{margin-top:8px}' +
    '.b{border:1px solid var(--edge);background:var(--field);border-radius:14px;padding:12px;font-size:15px;margin-top:8px;display:inline-flex;align-items:center;justify-content:center;gap:6px}' +
    '.b.warn{background:var(--warn);color:#fff;border-color:transparent}.b.acc{background:var(--acc);color:#fff;border-color:transparent}' +
    '.bat.tap{cursor:pointer}.hl{grid-column:1/-1;justify-self:end;display:inline-flex;align-items:center;gap:6px;font:inherit;font-size:13px;font-weight:600;color:var(--acc);' +
    'background:var(--field);border:1px solid var(--edge);border-radius:999px;padding:6px 8px 6px 11px;cursor:pointer}' +
    '.hro{margin:0 0 12px;font-size:14px;color:var(--mut);min-height:24px}.hro b{color:var(--tx);font-weight:700}.hro .big{font-size:20px;margin-right:8px}' +
    '.chart{position:relative;padding-top:4px}.chart svg{display:block;width:100%;height:150px;overflow:visible}.gl{stroke:var(--edge);stroke-width:1}' +
    '.ar{fill:var(--acc);opacity:.18}.ln{fill:none;stroke:var(--acc);stroke-width:2.5;stroke-linejoin:round;stroke-linecap:round}.cur{stroke:var(--tx);stroke-width:1.5;stroke-dasharray:4 3}' +
    '.br{fill:var(--acc)}.br.low{fill:var(--warn)}.br.zero{opacity:.35}.pick .br{opacity:.4}.pick .br.sel{opacity:1}.hit{fill:transparent;cursor:pointer}' +
    '.ymax{position:absolute;right:0;top:-14px;font-size:11px;color:var(--mut)}.axis{display:flex;justify-content:space-between;font-size:12px;color:var(--mut);margin-top:8px}' +
    '.hc[class*=src-] h3 svg{color:var(--si)}.hc[class*=src-] .br{fill:var(--sf);stroke:var(--so);stroke-width:1;vector-effect:non-scaling-stroke}' +
    '.hc h3{margin-bottom:4px}.hnote{font-size:13px;margin:16px 4px}' +
    '.card{border-radius:24px;padding:18px;margin-top:14px}.card h3{margin:0 0 8px;font-size:17px;display:flex;align-items:center;gap:8px}.card h3 svg{color:var(--acc)}' +
    '.mut{color:var(--mut);font-size:14px;margin:6px 0}.warnt{color:var(--warn);font-size:14px}.lab{font-size:14px;margin:14px 0 6px}' +
    'label{display:block;font-size:14px;margin:10px 0}select,input{display:block;width:100%;margin-top:6px;padding:11px 12px;border-radius:12px;border:1px solid var(--edge);background:var(--field)}select{-webkit-appearance:none;appearance:none;padding-right:36px;background-image:url("data:image/svg+xml,%3Csvg xmlns=%27http://www.w3.org/2000/svg%27 width=%2712%27 height=%2712%27 viewBox=%270 0 12 12%27%3E%3Cpath d=%27M3 4.5l3-3 3 3M3 7.5l3 3 3-3%27 fill=%27none%27 stroke=%27%23999%27 stroke-width=%271.5%27 stroke-linecap=%27round%27/%3E%3C/svg%3E");background-repeat:no-repeat;background-position:right 14px center}' +
    '.row input{margin-top:8px}input#code{letter-spacing:4px;text-align:center}ol{padding-left:20px}' +
    '.sw4{display:grid;grid-template-columns:repeat(4,1fr);gap:8px}.swatch{border:1px solid var(--edge);background:var(--field);border-radius:16px;padding:10px 4px;font-size:13px;display:flex;flex-direction:column;align-items:center;gap:6px}' +
    '.swatch i{width:34px;height:34px;border-radius:50%;border:2px solid var(--edge)}.swatch.sel{border-color:var(--acc);box-shadow:0 0 0 2px var(--acc) inset}' +
    '.s-spring i{background:linear-gradient(135deg,#9fd48a,#f3b8cf)}.s-summer i{background:linear-gradient(135deg,#ffc35c,#6cc3e8)}.s-autumn i{background:linear-gradient(135deg,#d9874a,#8c4a2a)}.s-winter i{background:linear-gradient(135deg,#9cc8ef,#e8eef6)}' +
    '.tile.actile{min-height:0}.actile{flex-direction:row;align-items:center;width:100%;gap:12px}.actile .nm{flex:1;display:flex;flex-direction:column;font-weight:600}.actile .nm small{margin:2px 0 0}.actile.on small{color:var(--acc)}.actile>svg{color:var(--mut)}.acs .act b{text-align:center;font-size:24px}.acs .seg{margin-bottom:4px}.acs>p:first-child{position:relative}.acre{position:absolute;right:0;top:50%;transform:translateY(-50%);border:0;background:none;padding:6px;line-height:0;color:var(--acc)}.acre:disabled{opacity:.35}.seg button:disabled{opacity:.45;cursor:default}.acs p.lab{font-weight:400;text-align:left}.acs p.lab{font-size:14px;margin:12px 0 6px}' +
    '.seg.wrap{flex-wrap:wrap}.seg.wrap button{flex:1 0 auto}.seg{display:flex;background:var(--field);border:1px solid var(--edge);border-radius:14px;padding:3px}.seg button{flex:1;border:0;background:none;padding:9px;border-radius:11px;font-size:14px}.seg button.sel{background:var(--acc);color:#fff}.keepl{display:flex;flex-wrap:wrap;gap:6px;margin:6px 0 12px}.keepl button{border:1px solid var(--edge);background:var(--field);padding:8px 12px;border-radius:12px;font-size:14px}.keepl button.sel{background:var(--acc);border-color:var(--acc);color:#fff}' +
    '.wf{display:flex;gap:10px;align-items:flex-start;margin:12px 0}.wn{width:28px;height:28px;border-radius:50%;background:var(--field);display:grid;place-items:center;font-size:13px;margin-top:12px;flex:none}.wf>div{flex:1}' +
    '.b.wide{display:flex;width:100%;margin-top:14px}.b.sm{padding:7px 12px;font-size:13px;margin:0;flex:none}' +
    '.btime{grid-column:1/-1}.kv .btime b{font-size:24px;font-weight:700;line-height:1.15;letter-spacing:-.01em}.kv .btime span{font-size:13px}' +
    '.bat.ls{flex-wrap:wrap}.bfoot{flex:0 0 100%;display:flex;justify-content:space-between;gap:8px}' +
    '.kvb{display:block;margin:0;padding:0;border:0;background:none;font:inherit;color:inherit;text-align:left;cursor:pointer}' +
    '.kvb span{display:inline-flex;align-items:center;gap:2px;color:var(--acc);font-weight:600}' +
    '.lsplit{flex:0 0 100%;margin-top:14px;padding-top:12px;border-top:1px solid var(--edge)}' +
    '.ltag{margin-left:auto;font-size:13px;font-weight:600;padding:2px 9px;border-radius:20px;background:var(--field);color:var(--acc)}.ltag.w{color:var(--warn)}.lwarn{background:var(--wbg)}.lwarn .lrow+h3{margin-top:16px}.home .card{margin-bottom:12px}.tip{flex:none;border:0;background:none;color:var(--mut);padding:8px;margin:-8px;line-height:0;vertical-align:middle;cursor:pointer}.card h3 .tip svg,.lrow .tip svg{color:var(--mut)}.card{position:relative}.tipb{display:none;position:absolute;left:14px;right:14px;z-index:7;margin-top:28px;padding:12px 14px;border-radius:14px;background:var(--tip);color:var(--tipt);font-size:14px;font-weight:400;line-height:1.4;box-shadow:0 8px 24px rgba(0,0,0,.25);white-space:normal}h3:has(>.tip){position:relative}h3>.tipb{left:0;right:0;top:100%;margin-top:6px}.lrow .tipb,.lrow.mut .tipb{color:var(--tipt)}.ladd .b{flex:0 0 84px;margin-top:8px}.tipb i{display:block;font-style:normal}.tipb i+i{margin-top:6px}.tipb.on{display:block}@media(hover:hover){.tip:hover+.tipb{display:block}}.card:has(.tipb.on),.card:has(.tip:hover){z-index:6}.lpick{flex:none;width:26px;height:26px;border-radius:50%;border:2px solid var(--mut);display:flex;align-items:center;justify-content:center}.lpick.on{background:var(--acc);border-color:var(--acc);color:#fff}button.lrow>svg:last-child{color:var(--mut)}button.lrow:last-of-type{border:0}.hro span{color:var(--mut)}' +
    '.lrow small.ln{display:block;font-size:13px;line-height:1.35}.lrow select{width:52%;flex:none;margin:0;padding:8px 24px 8px 8px;text-overflow:ellipsis}select.w{color:var(--warn)}button.lrow{width:100%;background:none;border:0;border-bottom:1px solid var(--edge);text-align:left}' +
    '.huge{font-size:40px;font-weight:700;line-height:1.1;margin:6px 0 8px;font-variant-numeric:tabular-nums}.lmeter{height:8px;border-radius:5px;background:var(--field);overflow:hidden}.lmeter i{display:block;height:100%;background:var(--acc)}' +
    '.lsteps{display:flex;gap:5px;margin:0 4px 14px}.lsteps i{flex:1;height:4px;border-radius:3px;background:var(--field)}.lsteps .on{background:var(--acc)}' +
    '.lchips{display:flex;flex-wrap:wrap;gap:7px;margin:8px 0}.lchips button{padding:8px 14px;border-radius:20px;border:1px solid var(--edge);background:var(--field);font-size:14px}.lchips .on{background:var(--acc);color:#fff}' +
    '.lx{border:0;background:none;color:var(--mut);padding:4px;vertical-align:middle}.b:disabled{opacity:.45}' +
    '.lbar{display:flex;gap:3px;height:12px;border-radius:6px;overflow:hidden;margin:0 0 6px}.lbar i{background:var(--acc);min-width:3px}' +
    '.lrow .dot{width:10px;height:10px;border-radius:3px;background:var(--acc);flex:0 0 auto}' +
    '.lrow{display:flex;align-items:center;gap:10px;padding:9px 0;border-bottom:1px solid var(--edge)}.lrow:last-child{border:0}.lrow>svg{color:var(--lc,var(--acc));flex:0 0 auto}' +
    '.lrow span{flex:1;min-width:0}.lrow small{color:var(--mut)}.lrow em{font-style:normal;color:var(--mut);font-size:13px;min-width:52px;text-align:right}.lrow em.w{min-width:0}.lrow.mut span{color:var(--mut)}' +
    'main.pg{max-width:680px;margin-left:auto;margin-right:auto}header:has(+main.pg){max-width:680px;margin-left:auto;margin-right:auto}main.pg>.card:first-child{margin-top:0}main.pg>.card>.mut:first-child,main.pg>.card>.lab:first-child,main.pg>.card>label:first-child,main.pg>.card>.acr:first-child{margin-top:0}main.pg>.card>.acr:first-child{border-top:0;padding-top:0}' +
    '.snav{padding:2px 14px}.srow{display:flex;align-items:center;gap:12px;width:100%;margin:0;padding:14px 2px;border:0;border-bottom:1px solid var(--edge);background:none;font:inherit;color:inherit;text-align:left;cursor:pointer}' +
    '.srow:last-child{border:0}.srow>svg:first-child{color:var(--acc);flex:0 0 auto}.srow>svg:last-child{color:var(--mut);flex:0 0 auto}.srow div{flex:1;min-width:0;display:flex;flex-direction:column;gap:2px}' +
    '@media(max-width:350px){header:has(+main.pg) h1{font-size:22px}}.srow i{font-style:normal}div.srow{cursor:default}main.pg>.list:first-child{margin-top:0}.acr>.b.sm{white-space:nowrap}' +
    '.srow b{font-size:16px;font-weight:600}.srow span{color:var(--mut);font-size:14px}.srow span.w{color:var(--warn)}' +
    '.list{border-radius:24px;padding:6px 12px;margin:12px 0}.ci{display:flex;align-items:center;gap:10px;padding:8px 0;border-bottom:1px solid var(--edge)}.ci:last-child{border:0}' +
    '.mv{display:flex;flex-direction:column;flex:none;border:1px solid var(--edge);border-radius:12px;background:var(--glass);overflow:hidden}' +
    '.mv button{border:0;background:none;padding:1px 6px;line-height:0;color:var(--tx)}.mv button+button{border-top:1px solid var(--edge)}.mv button:disabled{opacity:.25}' +
    '.ci input{margin:0;flex:1;min-width:0}.ci.off input,.ci.off .bub{opacity:.45}.pk{cursor:pointer;color:var(--acc)}' +
    '.icons{display:grid;grid-template-columns:repeat(6,1fr);gap:8px;justify-items:center}.icons .bub{width:46px;height:46px;cursor:pointer}.icons .bub.sel{background:var(--acc);color:#fff}' +
    'main.logs{font:12px/1.45 ui-monospace,Menlo,Consolas,monospace;border-radius:18px;padding:10px;overflow-x:auto}' +
    'pre.crash{font:12px/1.45 ui-monospace,Menlo,Consolas,monospace;white-space:pre-wrap;word-break:break-all;background:var(--edge);border-radius:10px;padding:8px;margin:8px 0;user-select:text}' +
    '.ll{white-space:pre-wrap;word-break:break-word;border-bottom:1px solid var(--edge);padding:2px 0}.ll.E{color:var(--warn)}.ll.W{color:#c98a1b}.ll.D,.ll.V{color:var(--mut)}' +
    '.dots{display:flex;gap:6px;justify-content:center;margin:4px 0 14px}.dots i{width:8px;height:8px;border-radius:4px;background:var(--edge);transition:all .3s}.dots i.cur{width:26px;background:var(--acc)}.dots i.done{background:var(--acc);opacity:.5}' +
    '.wiz{padding:22px}.wiz h3{font-size:22px;justify-content:center;margin:6px 0 10px}.wiz p,.wiz ol{font-size:15px}.wiz ol li{margin:6px 0}' +
    '.hero{width:76px;height:76px;margin:4px auto 6px;border-radius:50%;display:grid;place-items:center;background:var(--acc);color:#fff;box-shadow:0 0 30px var(--acc)}' +
    '.okt{display:flex;align-items:center;gap:6px;color:#3f9a47;font-weight:600}.wait{animation:pulse 1.6s ease-in-out infinite}@keyframes pulse{50%{opacity:.4}}' +
    '.opt{display:block;width:100%;text-align:left;margin:10px 0 0;padding:14px;border-radius:18px;border:1px solid var(--edge);background:var(--field)}.opt b{display:block}.opt span{font-size:13px;color:var(--mut)}.opt.sel{border-color:var(--acc);box-shadow:0 0 0 2px var(--acc) inset}' +
    '.tag{display:inline-block;margin-left:8px;padding:1px 7px;border-radius:9px;border:1px solid var(--edge);font-size:.7em;font-weight:600;vertical-align:middle;opacity:.8}.qr{display:block;width:min(260px,100%);margin:12px auto;border-radius:8px}.stores{display:flex;flex-wrap:wrap;gap:2px;align-items:center;margin:6px 0}.stores a,.stores img{display:block}.stores .apl{height:40px;margin:10px 0}.stores .gpl{height:60px}.storeqr{display:none;align-items:center;gap:16px;margin:6px 0 10px}.storeqr .qr{width:132px;margin:0;flex:none}.legal{font-size:11px}@media(min-width:700px){.storeqr{display:flex}}.pair{margin-top:10px}.pair.ask{border-top:1px solid var(--edge);padding-top:10px}' +
    // Level. Amber marks the saved hitch height, in every theme.
    '.lvtile{margin-top:12px}.lv{--lva:#c8740c}[data-tone=dark] .lv{--lva:#f2a83b}' +
    '.lvd{display:block;width:100%;height:180px;fill:var(--mut)}.lvd .c0{fill:#fbfaf7}.lvd .c1{fill:#34322f}.lvd .c2{fill:#191817}.lvd .c3{fill:#5e717c}.lvd .c4{fill:#8e8c88}.lvd .c5{fill:#4a4845}.lvd .c6{fill:#d98a1c}.lvd .c7{fill:#b9b5ae}.lvd .c8{fill:#c2231c}.lvd .c9{fill:#f0a030}' +
    '[data-tone=dark] .lvd .c0{fill:#efece6}[data-tone=dark] .lvd .c1{fill:#5d5851}[data-tone=dark] .lvd .c2{fill:#4a4640}[data-tone=dark] .lvd .c3{fill:#5e717c}[data-tone=dark] .lvd .c4{fill:#9a968f}[data-tone=dark] .lvd .c5{fill:#7c776f}[data-tone=dark] .lvd .c6{fill:#e09a35}[data-tone=dark] .lvd .c7{fill:#a8a39b}[data-tone=dark] .lvd .c8{fill:#d8433a}[data-tone=dark] .lvd .c9{fill:#f0a030}' +
    '.lvd .lvg{stroke:var(--mut);stroke-opacity:.5;stroke-width:8}.lvd .lva,.lvd .lvb{fill:none;stroke:var(--lva);stroke-width:17;stroke-linecap:round;stroke-linejoin:round}.lvd .lvb{stroke:var(--mut)}' +
    '.lv>.seg{margin-bottom:8px}.lvz{padding:22px 4px 18px}.lvz+.lvz{border-top:1px solid var(--edge)}.lvr{display:flex;justify-content:space-between;align-items:flex-end;margin-top:6px}.lvr p{margin:0;font-size:19px;font-weight:600}' +
    '.lvn{display:block;font-size:60px;line-height:1.05;font-weight:600;letter-spacing:-.035em;font-variant-numeric:tabular-nums}.lvn small{font-size:28px;font-weight:500;letter-spacing:0;margin-left:5px}.lvs{text-align:right;color:var(--mut);font-size:17px;line-height:1.4;padding-bottom:8px}.lvs i{display:block;font-style:normal}' +
    '.lvz.big{padding-top:28px}.lvz.big .lvd{height:220px}.lvz.big .lvr{margin-top:20px}.lvz.big .lvr p{font-size:22px}.lvz.big .lvn{font-size:92px}.lvz.big .lvn small{font-size:36px}.lvf{margin-top:20px}.lvf p{margin:0;color:var(--mut);font-size:16px}.lvf .row .b{min-height:48px}' +
    '.lvp{position:relative;padding:14px 4px;border-top:1px solid var(--edge)}.lvp>div{display:flex;align-items:center;gap:12px;min-height:48px}.lvp>div>svg{flex:none;color:var(--mut)}.lvp p{flex:1;min-width:0;margin:0;font-size:17px}.lvp p b{font-weight:600}.lvp p .at{display:block;color:var(--mut);font-size:15px;margin-top:2px}.lvp .tip{padding:13px;margin:-13px -13px -13px -8px}.lvp .tipb{bottom:calc(100% - 8px);left:0;right:0;margin:0}.lvp em{display:grid;color:var(--lva)}.lvp .b{min-width:48px;min-height:44px;margin:0}.lvp .row{margin-top:10px}.lvp .row .b{flex:1}' +
    '.lvw{display:inline-block;width:.8em;height:.8em;margin:0 .45em;vertical-align:-.06em;box-sizing:border-box;border-radius:50%;border:.13em solid var(--edge);border-top-color:var(--acc);animation:lvw 1s linear infinite}.lvm .lvw{margin-left:0}@keyframes lvw{to{transform:rotate(360deg)}}@media(prefers-reduced-motion:reduce){.lvw{display:none}}' +
    '.lvm{padding:36px 4px 8px}.lvm h2{margin:0;justify-content:flex-start;font-size:26px;color:var(--tx);letter-spacing:-.01em}.lvm p{margin:6px 0 20px;color:var(--mut);font-size:16px}' +
    'label.lvi{display:flex;align-items:center;gap:8px;font-size:16px;margin:0;padding:12px 0 0}.lvi span{flex:1}.lvi input{width:110px;margin:0;text-align:right}.lvi em{font-style:normal;color:var(--mut);width:28px}' +
    'a.b{display:block;box-sizing:border-box;text-align:center;text-decoration:none}' +
    '.codes ol{columns:2;font:15px/1.9 ui-monospace,Menlo,monospace;padding-left:24px}.codes p{text-align:left}' +
    'details{margin:10px 0}summary{cursor:pointer;font-size:15px;padding:6px 0}' +
    '.srcs{display:grid;grid-template-columns:repeat(3,1fr);border-radius:22px;padding:14px 4px}' +
    '.srci{padding:2px 12px;border-left:1px solid var(--edge);cursor:default;user-select:none}.srci:first-child{border-left:0}' +
    '.si{display:flex;align-items:center;gap:6px;font-size:13px;color:var(--mut)}.srci b{display:block;font-size:17px;font-weight:600;margin-top:4px;color:var(--mut)}' +
    '.srci.on .si{color:var(--si)}.srci.on b{color:var(--tx)}' +
    '.flow{display:block;height:3px;border-radius:2px;background:var(--edge);margin-top:8px;overflow:hidden}.flow i{display:block;height:100%;width:40%;border-radius:2px;background:var(--sf);box-shadow:inset 0 -1px 0 var(--so);animation:flow 1.8s linear infinite}' +
    '@keyframes flow{from{transform:translateX(-100%)}to{transform:translateX(250%)}}@media(prefers-reduced-motion:reduce){.flow i{animation:none;width:100%}}' +
    '@media(max-width:600px){.ci{flex-wrap:wrap}.ci input{flex:1 1 calc(100% - 120px)}.ci [data-act=vis]{order:1}.ci .fx,.ci .mv,.ci [data-act=dimtog],.ci [data-act=grptog]{order:2}}' +
    '.fx{font-size:11px;padding:3px 8px;border-radius:99px;background:var(--field);border:1px solid var(--edge);color:var(--mut);flex:none}' +
    '.fx.tg{font:inherit;font-size:11px;cursor:pointer;opacity:.6}.fx.tg.sel{opacity:1;background:var(--acc);border-color:transparent;color:#fff}' +
    '.nav{margin-top:16px}.b:disabled{opacity:.45}' +
    '.foot{text-align:center;color:var(--mut);font-size:12px;margin-top:26px}' +
    // Tablets and computers. Short screens (a phone on its side) keep the phone layout.
    // 700 px up (iPads in portrait): one wider column. 960 px up: battery and water beside the switches.
    '@media(min-width:700px) and (min-height:480px){' +
      '#app{padding:0 24px 32px;max-width:780px}#app.v-customise{max-width:720px}' +
      '.grid,.hcol .grid{grid-template-columns:repeat(auto-fill,minmax(132px,1fr))}' +
      '.sheet{top:50%;bottom:auto;max-width:520px;transform:translateY(-50%)}' +
    '}' +
    '@media(min-width:960px) and (min-height:480px){' +
      '#app.v-home,#app.v-settings,#app.v-help,#app.v-logs,#app.v-history{max-width:1060px}' +
      '.home{display:grid;grid-template-columns:minmax(320px,400px) minmax(0,1fr);column-gap:24px;align-items:start}' +
      '.home>.caps,.home>.foot{grid-column:1/-1}.hcol>h2:first-child{margin-top:4px}' +
      'main.two{display:grid;grid-template-columns:minmax(0,1fr) minmax(0,1fr);column-gap:18px;align-items:start}' +
      'main.two>.scol>.card:first-child{margin-top:0}' +
      '.hist{display:grid;grid-template-columns:1fr 1fr;gap:16px}.hist>.card{margin:0}.hist>.hnote{grid-column:1/-1;margin-top:0}' +
    '}' +
    '@media(min-width:1100px) and (min-height:480px){' +
      'body{font-size:17px}h1{font-size:34px}' +
      '#app.v-home{max-width:1320px}.home{grid-template-columns:minmax(340px,420px) minmax(0,1fr);column-gap:28px}' +
      '.rw,.ring{width:140px;height:140px}.rl b{font-size:38px}.kv b{font-size:20px}' +
      '.hcol .grid{grid-template-columns:repeat(auto-fill,minmax(150px,1fr));gap:12px}.tile{min-height:120px}' +
      '.lvl{height:100px;width:42px;border-radius:21px}' +
    '}' +
    '@media(min-width:700px) and (min-height:480px){.lvzs{display:grid;grid-template-columns:1fr 1fr;gap:36px}.lvz+.lvz{border-top:0}}' +
    // Mouse and keyboard
    '@media(hover:hover) and (pointer:fine){.tile:hover{transform:translateY(-2px)}.b:hover,.opt:hover,.swatch:hover,.cap:hover{filter:brightness(1.04)}}' +
    'button:focus-visible,a:focus-visible,input:focus-visible,select:focus-visible{outline:2px solid var(--acc);outline-offset:2px}' +
    '.toast{position:fixed;left:50%;bottom:24px;transform:translateX(-50%);background:rgba(20,16,12,.88);color:#fff;padding:11px 18px;border-radius:16px;font-size:14px;z-index:9;max-width:90%}';

  function boot() {
    var st = document.createElement('style'); st.textContent = CSS; document.head.appendChild(st);
    var vp = document.createElement('meta'); vp.name = 'viewport'; vp.content = 'width=device-width,initial-scale=1,viewport-fit=cover';
    document.head.appendChild(vp);
    applyLook();
    document.body.innerHTML = '<div id="app"></div>';
    root = document.getElementById('app');
    render();
    connect();
    // The unit pings every 10 seconds. A phone that slept, or a link that dropped, can leave the
    // stream open with nothing arriving and no error, so the page would show old states until a
    // reload. After 30 quiet seconds, or on coming back to the page after that, open a new one.
    setInterval(function () { if (!away && stale()) connect(); reloadIfIdle(); }, 5000);
    // The unit stays connected to the display while a page is open, so close the stream as soon as
    // the page is hidden (a phone may stop its timers right after). Coming back opens a new one.
    function seen() {
      away = document.visibilityState !== 'visible';
      if (!away) freshen();
      else if (es) { es.close(); es = null; }
    }
    document.addEventListener('visibilitychange', seen);
    window.addEventListener('pageshow', seen);
    window.addEventListener('pagehide', function () { away = true; if (es) { es.close(); es = null; } });
    seen();
    loadAuth();
  }
  var es = null, away = false, heard = 0, fails = 0, STALE_MS = 30000, QUIET_MS = 15000;
  // Open with nothing heard for 30 seconds, or refused by the unit (the browser won't retry that):
  // try again after 5 seconds, then 10, 20 and 30 while it keeps refusing.
  function stale() {
    var quiet = Date.now() - heard;
    return !es || quiet > STALE_MS || es.readyState === 2 && quiet > Math.min(STALE_MS, 5000 * Math.pow(2, fails));
  }
  // Back on the page, or about to switch something: a ping missed means the stream may be dead,
  // so open a new one now rather than waiting out the 30 seconds.
  function freshen() { if (!es || es.readyState === 2 || Date.now() - heard > QUIET_MS) connect(); }
  // What the live updates carry is set when they open, and signing in again ends this browser's last
  // sign-in. So open them again, here and in its other windows.
  function signInChanged() {
    try { localStorage.cvSigned = Date.now(); } catch (e) {}
    if (!away) connect();
  }
  window.addEventListener('storage', function (e) { if (e.key === 'cvSigned' && !away && es) connect(); });
  function connect() {
    if (es) { if (es.readyState === 2) fails++; es.close(); }
    heard = Date.now();
    var s = es = new EventSource('/events');
    function hear() { if (s === es) heard = Date.now(); }
    s.addEventListener('state', function (m) { hear(); try { onState(JSON.parse(m.data)); } catch (e) {} });
    s.addEventListener('log', function (m) { hear(); logLine(m.data); });
    s.addEventListener('ping', function () { hear(); if (!live) { live = true; schedule(); } });
    s.addEventListener('open', function () { hear(); fails = 0; live = true; schedule(); if (pageFw) loadAuth(); });
    // Signed out (password changed elsewhere, or signed out here): show the sign-in page.
    s.addEventListener('error', function () {
      fetch('/auth/state', { cache: 'no-store' }).then(function (r) { return r.json(); })
        .then(function (j) { if (j.set && !j.signed_in) location.replace('/'); }).catch(function () {});
    });
  }
  if (document.readyState === 'loading') document.addEventListener('DOMContentLoaded', boot); else boot();
})();
