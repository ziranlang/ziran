import { events } from "./events.ts";
import { eventHost } from "./event-host.ts";
import {
  component,
  createElement,
  createRoot,
  useEffect,
  useRef,
  useState
} from "ziran/react";
import {
  AccessibilityInfo,
  ActivityIndicator,
  ProgressBarAndroid,
  ImageBackground,
  KeyboardAvoidingView,
  DrawerLayoutAndroid,
  RefreshControl,
  ScrollView,
  Switch,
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
  Pressable,
  PushNotificationIOS,
  ReactNativeVersion,
  SafeAreaView,
  Settings,
  Share,
  StatusBar,
  StyleSheet,
  Systrace,
  Text,
  TextInput,
  ToastAndroid,
  TouchableHighlight,
  TouchableNativeFeedback,
  TouchableOpacity,
  TurboModuleRegistry,
  UTFSequence,
  Vibration,
  View,
  VirtualViewMode,
  renderApplication,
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
import { elements, tree, types } from "./elements.ts";
import { hooks, useHooks } from "./hooks.ts";
import { layout } from "./layout.ts";
import { notifications } from "./notifications.ts";
import { platform } from "./platform.ts";
import { services } from "./services.ts";
import { values } from "./values.ts";

const native: any = {
  AccessibilityInfo,
  ActivityIndicator,
  ProgressBarAndroid,
  ImageBackground,
  KeyboardAvoidingView,
  DrawerLayoutAndroid,
  RefreshControl,
  ScrollView,
  Switch,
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
  Pressable,
  PushNotificationIOS,
  ReactNativeVersion,
  SafeAreaView,
  Settings,
  Share,
  StatusBar,
  StyleSheet,
  Systrace,
  Text,
  TextInput,
  ToastAndroid,
  TouchableHighlight,
  TouchableNativeFeedback,
  TouchableOpacity,
  TurboModuleRegistry,
  UTFSequence,
  Vibration,
  View,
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

const trees: any = {};
const components = [...new Set(Object.values(types))];
const Trees = component(() => (
  <View>
    {components.map((name: any) => {
      trees[name] ??= {};
      return <View key={name}>{tree(createElement, native, name, trees[name])}</View>;
    })}
  </View>
));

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
      ...services(native, () => trees),
      ...notifications(native),
      ...hooks(native, renders.current),
      ...elements(() => trees, native),
      ...events(eventHost(native, createElement, renderApplication)),
      ...layout(async () => {
        // Many boxes slow the frames that the animation cases need, so they come last.
        setBoxes(true);
        await wait(1000);
        return measured();
      })
    ];
    measure(cases, (line: any) => console.log(line));
  }, [turn]);
  return boxes ? <Boxes /> : <Trees />;
});
const render = createRoot(Main);

export default (
  <window title="react-native" w={800} h={600}>
    <main>{render()}</main>
  </window>
);
