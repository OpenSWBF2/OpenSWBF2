#include "UiBlurEffect.h"
#include <RmlUi/Core/Math.h>
#include <RmlUi/Core/PropertyDefinition.h>
#include <RmlUi/Core/PropertyDictionary.h>

#include "RedEngineFL/Util/RedLog.h"

using namespace Rml;

namespace {

const float kMaxWidthDp = 1.0f;
const int kMaxWidthPx = 4;
const float kMinDpRatio = 1.5f;
float sfDpRatio = 1.0f;

}

UiBlurEffect::UiBlurEffect()
{
	width_dp = 0.f;
	width = 0;
	SetLayer(Layer::Back);
}

UiBlurEffect::~UiBlurEffect() {}

void UiBlurEffect::SetDpRatio(float ratio)
{
	sfDpRatio = ratio;
}

bool UiBlurEffect::HasUniqueTexture() const
{
	return true;
}

bool UiBlurEffect::Initialise(float _width_dp)
{
	if (!(_width_dp > 0.f && _width_dp <= kMaxWidthDp))
		return false;

	width_dp = _width_dp;
	width = 0;
	return true;
}

bool UiBlurEffect::InitialisePx(float width_px)
{
	width_dp = 0.f;
	const UiBlurEffect& self = *this;
	return width_px <= float(kMaxWidthPx) && self.Initialise(int(width_px));
}

int UiBlurEffect::ResolveWidth() const
{
	if (width_dp == 0.f)
		return width;

	const int resolved = sfDpRatio < kMinDpRatio ? 0 : Math::Min(int(Math::Round(width_dp * sfDpRatio)), kMaxWidthPx);
	if (resolved != width)
	{
		width = 0;
		Initialise(resolved);
	}
	return width;
}

bool UiBlurEffect::Initialise(int _width) const
{
	if (_width <= 0)
		return false;

	width = _width;

	const float std_dev = .4f * float(width);
	const float two_variance = 2.f * std_dev * std_dev;
	const float gain = 1.f / Math::SquareRoot(Math::RMLUI_PI * two_variance);

	float sum_weight = 0.f;

	// We separate the blur filter into two passes, horizontal and vertical, for performance reasons.
	filter_x.Initialise(Vector2i(width, 0), FilterOperation::Sum);
	filter_y.Initialise(Vector2i(0, width), FilterOperation::Sum);

	for (int x = -width; x <= width; ++x)
	{
		float weight = gain * Math::Exp(-Math::SquareRoot(float(x * x) / two_variance));

		filter_x[0][x + width] = weight;
		filter_y[x + width][0] = weight;
		sum_weight += weight;
	}

	// Normalize the kernels
	for (int x = -width; x <= width; ++x)
	{
		filter_x[0][x + width] /= sum_weight;
		filter_y[x + width][0] /= sum_weight;
	}

	return true;
}

bool UiBlurEffect::GetGlyphMetrics(Vector2i& origin, Vector2i& dimensions, const FontGlyph& /*glyph*/) const
{
	if (ResolveWidth() > 0 && dimensions.x * dimensions.y > 0)
	{
		origin.x -= width;
		origin.y -= width;

		dimensions.y += 2 * width;
		dimensions.x += 2 * width;

		return true;
	}

	return false;
}

void UiBlurEffect::GenerateGlyphTexture(byte* destination_data, const Vector2i destination_dimensions, int destination_stride,
	const FontGlyph& glyph) const
{
	const Vector2i buf_dimensions = destination_dimensions;
	const int buf_stride = buf_dimensions.x;
	const int buf_size = buf_dimensions.x * buf_dimensions.y;
	Vector<byte> x_output(buf_size);

	filter_x.Run(x_output.data(), buf_dimensions, buf_stride, ColorFormat::A8, glyph.bitmap_data, glyph.bitmap_dimensions, Vector2i(width),
		glyph.color_format);

	filter_y.Run(destination_data, destination_dimensions, destination_stride, ColorFormat::RGBA8, x_output.data(), buf_dimensions, Vector2i(0),
		ColorFormat::A8);

	FillColorValuesFromAlpha(destination_data, destination_dimensions, destination_stride);
}

UiBlurEffectInstancer::UiBlurEffectInstancer() : id_width(PropertyId::Invalid), id_color(PropertyId::Invalid), mbWarned(false)
{
	id_width = RegisterProperty("width", "1px", true).AddParser("length").GetId();
	id_color = RegisterProperty("color", "white", false).AddParser("color").GetId();
	RegisterShorthand("font-effect", "width, color", ShorthandType::FallThrough);
}

UiBlurEffectInstancer::~UiBlurEffectInstancer() {}

SharedPtr<FontEffect> UiBlurEffectInstancer::InstanceFontEffect(const String& /*name*/, const PropertyDictionary& properties)
{
	const Property* width_property = properties.GetProperty(id_width);
	float width = width_property->Get<float>();
	Colourb color = properties.GetProperty(id_color)->Get<Colourb>();

	for (const Instance& instance : instances)
	{
		if (instance.width == width && instance.color == color && instance.unit == width_property->unit)
			return instance.font_effect;
	}

	auto font_effect = MakeShared<UiBlurEffect>();
	if ((width_property->unit == Unit::DP && font_effect->Initialise(width)) ||
		(width_property->unit == Unit::PX && font_effect->InitialisePx(width)))
	{
		font_effect->SetColour(color);
		instances.push_back(Instance{width, width_property->unit, color, font_effect});
		return font_effect;
	}

	if (!mbWarned)
	{
		mbWarned = true;
		LOG(LogRender, Warning, "Ui font-effect blur refused: width must be above 0 and at most %d dp, or 1 to %d px",
			(int)kMaxWidthDp, kMaxWidthPx);
	}
	return nullptr;
}
