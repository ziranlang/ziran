import { component, createRoot, useEffect, useRef, useState } from "ziran/react";
import {
  AccessibilityInfo,
  ActionSheetIOS,
  Alert,
  Animated,
  AppRegistry,
  AppState,
  Appearance,
  AssetRegistry,
  BackHandler,
  DeviceEventEmitter,
  DeviceInfo,
  Dimensions,
  DynamicColorIOS,
  Easing,
  EventEmitter,
  I18nManager,
  Image,
  Keyboard,
  LayoutAnimation,
  Linking,
  LogBox,
  NativeAppEventEmitter,
  NativeComponentRegistry,
  NativeEventEmitter,
  NativeModules,
  PanResponder,
  PermissionsAndroid,
  PixelRatio,
  Platform,
  PushNotificationIOS,
  ReactNativeVersion,
  Settings,
  Share,
  StatusBar,
  StyleSheet,
  Systrace,
  TextInput,
  ToastAndroid,
  TouchableNativeFeedback,
  TurboModuleRegistry,
  UTFSequence,
  Vibration,
  VirtualViewMode,
  findNodeHandle,
  processColor,
  registerCallableModule,
  unstable_DEFAULT_INITIAL_NUM_TO_RENDER,
  unstable_VirtualArray,
  unstable_VirtualColumnGenerator,
  useAnimatedColor,
  useAnimatedValue,
  useAnimatedValueXY,
  useColorScheme,
  usePressability,
  useWindowDimensions
} from "ziran/react/native";
import { measure, wait } from "./case.ts";
import { animated } from "./animated.ts";
import { Boxes, measured } from "./boxes.tsx";
import { hooks, useHooks } from "./hooks.ts";
import { layout } from "./layout.ts";
import { notifications } from "./notifications.ts";
import { platform } from "./platform.ts";
import { services } from "./services.ts";
import { values } from "./values.ts";

const native: any = {
  AccessibilityInfo,
  ActionSheetIOS,
  Alert,
  Animated,
  AppRegistry,
  AppState,
  Appearance,
  AssetRegistry,
  BackHandler,
  DeviceEventEmitter,
  DeviceInfo,
  Dimensions,
  DynamicColorIOS,
  Easing,
  EventEmitter,
  I18nManager,
  Image,
  Keyboard,
  LayoutAnimation,
  Linking,
  LogBox,
  NativeAppEventEmitter,
  NativeComponentRegistry,
  NativeEventEmitter,
  NativeModules,
  PanResponder,
  PermissionsAndroid,
  PixelRatio,
  Platform,
  PushNotificationIOS,
  ReactNativeVersion,
  Settings,
  Share,
  StatusBar,
  StyleSheet,
  Systrace,
  TextInput,
  ToastAndroid,
  TouchableNativeFeedback,
  TurboModuleRegistry,
  UTFSequence,
  Vibration,
  VirtualViewMode,
  findNodeHandle,
  processColor,
  registerCallableModule,
  unstable_DEFAULT_INITIAL_NUM_TO_RENDER,
  unstable_VirtualArray,
  unstable_VirtualColumnGenerator,
  useAnimatedColor,
  useAnimatedValue,
  useAnimatedValueXY,
  useColorScheme,
  usePressability,
  useWindowDimensions
};

// Effects need a mounted view, and services such as window sizes need a window.
const Main = component(() => {
  const [turn, setTurn] = useState(1);
  const [boxes, setBoxes] = useState(false);
  const renders: any = useRef([]);
  const log: any = useRef([]);
  renders.current.push(useHooks(native, log.current));
  useEffect(() => {
    if (turn === 1) {
      setTurn(2);
      return;
    }
    const cases: any[] = [
      ...values(native),
      ...animated(native),
      ...platform(native),
      ...services(native),
      ...notifications(native),
      ...hooks(native, renders.current),
      ...layout(async () => {
        // Many boxes slow the frames that the animation cases need, so they come last.
        setBoxes(true);
        await wait(1000);
        return measured();
      })
    ];
    measure(cases, (line: any) => console.log(line));
  }, [turn]);
  return boxes ? <Boxes /> : <div>React Native coverage</div>;
});
const render = createRoot(Main);

export default (
  <window title="react-native" w={800} h={600}>
    <main>{render()}</main>
  </window>
);
