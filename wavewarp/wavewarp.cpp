#include <algorithm>
#include <cmath>
#include <memory>
#include <type_traits>
#include "ofxsImageEffect.h"
#include "ofxsMultiThread.h"
#include "../openfx/Support/Plugins/include/ofxsProcessing.H"
namespace {
constexpr double kPi = 3.14159265358979323846;
constexpr double kDisplacementPerWave = 10.0;
enum EdgeMode {
  kEdgeNone = 0,
  kEdgeTile = 1,
  kEdgeMirror = 2,
  kEdgeClamp = 3,
  kEdgeStretch = 4
};
int mapCoordinate(int coordinate, int lower, int upper, int edgeMode, bool &valid)
{
  const int length = upper - lower;
  if (coordinate >= lower && coordinate < upper) {
    valid = true;
    return coordinate;
  }
  if (length <= 0 || edgeMode == kEdgeNone) {
    valid = false;
    return lower;
  }
  valid = true;
  const int offset = coordinate - lower;
  if (edgeMode == kEdgeClamp || edgeMode == kEdgeStretch) {
    return std::clamp(coordinate, lower, upper - 1);
  }
  if (edgeMode == kEdgeTile) {
    return lower + ((offset % length) + length) % length;
  }
  const int period = 2 * length;
  const int reflected = ((offset % period) + period) % period;
  return lower + (reflected < length ? reflected : period - 1 - reflected);
}
template <typename Pixel, int Components, int Maximum>
class WaveProcessor : public OFX::ImageProcessor {
public:
  WaveProcessor(OFX::ImageEffect &effect, OFX::Image *source, int waveSize,
                double waveLength, double waveSpeed, double phase,
                double angle, int edgeMode, double stretchSize, double time,
                double pixelScale)
    : OFX::ImageProcessor(effect),
      source_(source),
      waveSize_(waveSize),
      waveLength_(waveLength),
      waveSpeed_(waveSpeed),
      phase_(phase),
      angle_(angle),
      edgeMode_(edgeMode),
      stretchSize_(stretchSize),
      time_(time),
      pixelScale_(pixelScale)
  {
  }
  void multiThreadProcessImages(OfxRectI window) override
  {
    const OfxRectI bounds = source_->getBounds();
    const double radians = angle_ * kPi / 180.0;
    const double directionX = std::cos(radians);
    const double directionY = std::sin(radians);
    const double normalX = -directionY;
    const double normalY = directionX;
    const double phaseOffset = phase_ * kPi / 180.0;
    const double temporalPhase = waveSpeed_ * 2.0 * kPi * time_;
    for (int y = window.y1; y < window.y2; ++y) {
      if (_effect.abort()) {
        break;
      }
      Pixel *destination = static_cast<Pixel *>(_dstImg->getPixelAddress(window.x1, y));
      for (int x = window.x1; x < window.x2; ++x) {
        const double relativeX = x + 0.5 - bounds.x1;
        const double relativeY = y + 0.5 - bounds.y1;
        const double distance = relativeX * directionX + relativeY * directionY;
        double wave = 0.0;
        for (int harmonic = 1; harmonic <= waveSize_; ++harmonic) {
          const double phase = (2.0 * kPi * harmonic * distance / waveLength_)
                             + phaseOffset + harmonic * temporalPhase;
          wave += std::sin(phase);
        }
        double displacement = wave * kDisplacementPerWave * pixelScale_;
        if (edgeMode_ == kEdgeStretch && stretchSize_ > 0.0) {
          const double distanceToEdge = std::min(
            std::min(relativeX, bounds.x2 - bounds.x1 - relativeX),
            std::min(relativeY, bounds.y2 - bounds.y1 - relativeY));
          const double edgeAmount = std::clamp(distanceToEdge / stretchSize_, 0.0, 1.0);
          const double edgeDamping = edgeAmount * edgeAmount * (3.0 - 2.0 * edgeAmount);
          displacement *= edgeDamping;
        }
        const double sampleX = x - normalX * displacement;
        const double sampleY = y - normalY * displacement;
        sampleBilinear(sampleX, sampleY, bounds, destination);
        destination += Components;
      }
    }
  }
private:
  bool samplePixel(int x, int y, const OfxRectI &bounds, double *pixel) const
  {
    bool validX = false;
    bool validY = false;
    const int mappedX = mapCoordinate(x, bounds.x1, bounds.x2, edgeMode_, validX);
    const int mappedY = mapCoordinate(y, bounds.y1, bounds.y2, edgeMode_, validY);
    if (!validX || !validY) {
      return false;
    }
    const Pixel *sourcePixel = static_cast<const Pixel *>(source_->getPixelAddress(mappedX, mappedY));
    if (!sourcePixel) {
      return false;
    }
    for (int component = 0; component < Components; ++component) {
      pixel[component] = static_cast<double>(sourcePixel[component]);
    }
    return true;
  }
  void sampleBilinear(double x, double y, const OfxRectI &bounds, Pixel *destination) const
  {
    const int x0 = static_cast<int>(std::floor(x));
    const int y0 = static_cast<int>(std::floor(y));
    const double fractionX = x - x0;
    const double fractionY = y - y0;
    const double weights[4] = {
      (1.0 - fractionX) * (1.0 - fractionY),
      fractionX * (1.0 - fractionY),
      (1.0 - fractionX) * fractionY,
      fractionX * fractionY
    };
    const int sampleX[4] = {x0, x0 + 1, x0, x0 + 1};
    const int sampleY[4] = {y0, y0, y0 + 1, y0 + 1};
    double values[4][Components] = {};
    bool present[4];
    for (int i = 0; i < 4; ++i) {
      present[i] = samplePixel(sampleX[i], sampleY[i], bounds, values[i]);
    }
    for (int component = 0; component < Components; ++component) {
      double value = 0.0;
      for (int i = 0; i < 4; ++i) {
        if (present[i]) {
          value += values[i][component] * weights[i];
        }
      }
      if constexpr (std::is_integral<Pixel>::value) {
        value = std::clamp(std::round(value), 0.0, static_cast<double>(Maximum));
      }
      destination[component] = static_cast<Pixel>(value);
    }
  }
  OFX::Image *source_;
  int waveSize_;
  double waveLength_;
  double waveSpeed_;
  double phase_;
  double angle_;
  int edgeMode_;
  double stretchSize_;
  double time_;
  double pixelScale_;
};
} // namespace
class WavePlugin : public OFX::ImageEffect {
public:
  explicit WavePlugin(OfxImageEffectHandle handle)
    : OFX::ImageEffect(handle),
      output_(fetchClip(kOfxImageEffectOutputClipName)),
      source_(fetchClip(kOfxImageEffectSimpleSourceClipName)),
      waveSize_(fetchIntParam("waveSize")),
      waveLength_(fetchDoubleParam("waveLength")),
      waveSpeed_(fetchDoubleParam("waveSpeed")),
      wavePhase_(fetchDoubleParam("wavePhase")),
      waveAngle_(fetchDoubleParam("waveAngle")),
      edgeCut_(fetchChoiceParam("edgeCut")),
      stretchSize_(fetchIntParam("stretchSize"))
  {
  }
  void render(const OFX::RenderArguments &args) override
  {
    std::unique_ptr<OFX::Image> destination(output_->fetchImage(args.time));
    if (!destination) {
      OFX::throwSuiteStatusException(kOfxStatFailed);
    }
    std::unique_ptr<OFX::Image> source(source_->fetchImage(args.time));
    const OFX::BitDepthEnum depth = destination->getPixelDepth();
    const OFX::PixelComponentEnum components = destination->getPixelComponents();
    const int count = components == OFX::ePixelComponentRGBA ? 4 :
                      components == OFX::ePixelComponentAlpha ? 1 : 0;
    if (count == 0) {
      OFX::throwSuiteStatusException(kOfxStatErrUnsupported);
    }
    if (source && (source->getPixelDepth() != depth ||
                   source->getPixelComponents() != components)) {
      OFX::throwSuiteStatusException(kOfxStatErrUnsupported);
    }
    const int size = std::clamp(waveSize_->getValueAtTime(args.time), 1, 32);
    const double length = std::max(1.0, waveLength_->getValueAtTime(args.time));
    const double speed = waveSpeed_->getValueAtTime(args.time);
    const double phase = wavePhase_->getValueAtTime(args.time);
    const double angle = waveAngle_->getValueAtTime(args.time);
    int edge = kEdgeNone;
    edgeCut_->getValueAtTime(args.time, edge);
    const double pixelScale = std::sqrt(args.renderScale.x * args.renderScale.y);
    const double scaledLength = length * pixelScale;
    const double scaledStretchSize = stretchSize_->getValueAtTime(args.time) * pixelScale;
    if (count == 4) {
      process<4>(depth, *destination, source.get(), args, size, scaledLength, speed, phase, angle, edge, scaledStretchSize, pixelScale);
    } else {
      process<1>(depth, *destination, source.get(), args, size, scaledLength, speed, phase, angle, edge, scaledStretchSize, pixelScale);
    }
  }
  bool getRegionOfDefinition(const OFX::RegionOfDefinitionArguments &args, OfxRectD &rod) override
  {
    rod = source_->getRegionOfDefinition(args.time);
    return true;
  }
  void getRegionsOfInterest(const OFX::RegionsOfInterestArguments &args,
                            OFX::RegionOfInterestSetter &rois) override
  {
    rois.setRegionOfInterest(*source_, source_->getRegionOfDefinition(args.time));
  }
private:
  template <int Components>
  void process(OFX::BitDepthEnum depth, OFX::Image &destination, OFX::Image *source,
               const OFX::RenderArguments &args, int size, double length,
               double speed, double phase, double angle, int edge,
               double stretchSize, double pixelScale)
  {
    if (!source) {
      switch (depth) {
        case OFX::eBitDepthUByte:
          fillTransparent<unsigned char, Components>(destination, args.renderWindow);
          break;
        case OFX::eBitDepthUShort:
          fillTransparent<unsigned short, Components>(destination, args.renderWindow);
          break;
        case OFX::eBitDepthFloat:
          fillTransparent<float, Components>(destination, args.renderWindow);
          break;
        default:
          OFX::throwSuiteStatusException(kOfxStatErrUnsupported);
      }
      return; 
    }
    switch (depth) {
      case OFX::eBitDepthUByte:
        run<unsigned char, Components, 255>(destination, source, args, size, length, speed, phase, angle, edge, stretchSize, pixelScale);
        break;
      case OFX::eBitDepthUShort:
        run<unsigned short, Components, 65535>(destination, source, args, size, length, speed, phase, angle, edge, stretchSize, pixelScale);
        break;
      case OFX::eBitDepthFloat:
        run<float, Components, 1>(destination, source, args, size, length, speed, phase, angle, edge, stretchSize, pixelScale);
        break;
      default:
        OFX::throwSuiteStatusException(kOfxStatErrUnsupported);
    }
  }
  template <typename Pixel, int Components>
  void fillTransparent(OFX::Image &destination, OfxRectI window)
  {
    for (int y = window.y1; y < window.y2; ++y) {
      Pixel *pixel = static_cast<Pixel *>(destination.getPixelAddress(window.x1, y));
      for (int x = window.x1; x < window.x2; ++x) {
        for (int c = 0; c < Components; ++c) {
          pixel[c] = 0;
        }
        pixel += Components;
      }
    }
  }
  template <typename Pixel, int Components, int Maximum>
  void run(OFX::Image &destination, OFX::Image *source,
           const OFX::RenderArguments &args, int size, double length,
           double speed, double phase, double angle, int edge,
           double stretchSize, double pixelScale)
  {
    WaveProcessor<Pixel, Components, Maximum> processor(
      *this, source, size, length, speed, phase, angle, edge, stretchSize,
      args.time, pixelScale);
    processor.setDstImg(&destination);
    processor.setRenderWindow(args.renderWindow);
    processor.process();
  }
  OFX::Clip *output_;
  OFX::Clip *source_;
  OFX::IntParam *waveSize_;
  OFX::DoubleParam *waveLength_;
  OFX::DoubleParam *waveSpeed_;
  OFX::DoubleParam *wavePhase_;
  OFX::DoubleParam *waveAngle_;
  OFX::ChoiceParam *edgeCut_;
  OFX::IntParam *stretchSize_;
};
mDeclarePluginFactory(WavePluginFactory, {}, {});
void WavePluginFactory::describe(OFX::ImageEffectDescriptor &desc)
{
  desc.setLabels("Wave Warp", "Wave Warp", "Wave Warp");
  desc.setPluginGrouping("BoutiqueFX");
  desc.addSupportedContext(OFX::eContextFilter);
  desc.addSupportedBitDepth(OFX::eBitDepthUByte);
  desc.addSupportedBitDepth(OFX::eBitDepthUShort);
  desc.addSupportedBitDepth(OFX::eBitDepthFloat);
  desc.setSingleInstance(false);
  desc.setHostFrameThreading(false);
  desc.setSupportsMultiResolution(true);
  desc.setSupportsTiles(false);
  desc.setTemporalClipAccess(false);
}
void WavePluginFactory::describeInContext(OFX::ImageEffectDescriptor &desc,
                                          OFX::ContextEnum)
{
  OFX::ClipDescriptor *source = desc.defineClip(kOfxImageEffectSimpleSourceClipName);
  source->addSupportedComponent(OFX::ePixelComponentRGBA);
  source->addSupportedComponent(OFX::ePixelComponentAlpha);
  source->setSupportsTiles(false);
  source->setIsMask(false);
  OFX::ClipDescriptor *output = desc.defineClip(kOfxImageEffectOutputClipName);
  output->addSupportedComponent(OFX::ePixelComponentRGBA);
  output->addSupportedComponent(OFX::ePixelComponentAlpha);
  output->setSupportsTiles(false);
  OFX::PageParamDescriptor *page = desc.definePageParam("Controls");
  OFX::IntParamDescriptor *size = desc.defineIntParam("waveSize");
  size->setLabels("Peaks", "Peaks", "Peaks");
  size->setHint("The size of the waves");
  size->setDefault(5.000);
  size->setRange(0.000, 40.000);
  size->setDisplayRange(0.000, 20.000);
  size->setDigits(3);
  size->setIncrement(0.100);
  page->addChild(*size);
  OFX::DoubleParamDescriptor *length = desc.defineDoubleParam("waveLength");
  length->setLabels("Amount", "Amount", "Amount");
  length->setHint("How much the waves distort.");
  length->setDefault(100.000);
  length->setRange(1.000, 10000.000);
  length->setDisplayRange(1.000, 1000.000);
  length->setDigits(3);
  length->setIncrement(1.000);
  page->addChild(*length);
  OFX::DoubleParamDescriptor *speed = desc.defineDoubleParam("waveSpeed");
  speed->setLabels("Speed", "Speed", "Speed");
  speed->setHint("How much the waves move.");
  speed->setDefault(0.000);
  speed->setRange(-100.000, 20.000);
  speed->setDisplayRange(-5.000, 5.000);
  speed->setIncrement(0.100);
  speed->setDigits(3);
  page->addChild(*speed);
  OFX::DoubleParamDescriptor *phase = desc.defineDoubleParam("wavePhase");
  phase->setLabels("Phase", "Phase", "Phase");
  phase->setHint("Phase offset in degrees.");
  phase->setDefault(0.000);
  phase->setRange(-360.000, 360.000);
  phase->setDisplayRange(-360.000, 360.000);
  phase->setIncrement(1.000);
  phase->setDigits(3);
  page->addChild(*phase);
  OFX::DoubleParamDescriptor *angle = desc.defineDoubleParam("waveAngle");
  angle->setLabels("Angle", "Angle", "Angle");
  angle->setHint("Direction of waves in degrees.");
  angle->setDefault(0.000);
  angle->setRange(-360.000, 360.000);
  angle->setDisplayRange(-360.000, 360.000);
  angle->setIncrement(1.0);
  angle->setDigits(3);
  page->addChild(*angle);
  OFX::ChoiceParamDescriptor *edge = desc.defineChoiceParam("edgeCut");
  edge->setLabels("Edges", "Edges", "Edges");
  edge->appendOption("None");
  edge->appendOption("Tile");
  edge->appendOption("Mirror");
  edge->appendOption("Hold");
  edge->appendOption("Stretch");
  edge->setDefault(kEdgeNone);
  page->addChild(*edge);
  OFX::IntParamDescriptor *stretchSize = desc.defineIntParam("stretchSize");
  stretchSize->setLabels("Stretch Size", "Stretch Size", "Stretch Size");
  stretchSize->setHint("How many pixels from the image edges to dampen the waves.");
  stretchSize->setDefault(100);
  stretchSize->setRange(0, 2000);
  stretchSize->setDisplayRange(10, 500);
  page->addChild(*stretchSize);
}
OFX::ImageEffect *WavePluginFactory::createInstance(OfxImageEffectHandle handle,
                                                     OFX::ContextEnum)
{
  return new WavePlugin(handle);
}
namespace OFX {
namespace Plugin {
void getPluginIDs(PluginFactoryArray &ids)
{
  static WavePluginFactory factory("com.boutiquefx.wave", 1, 0);
  ids.push_back(&factory);
}
}
}
