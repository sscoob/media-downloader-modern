/*
 *  Media Downloader Modern: presentation layer on top of Media Downloader.
 *  Licensed under GPLv2+, same as the rest of the project.
 */

#include "motion.h"
#include "theme.h"

#include <QAbstractItemView>
#include <QApplication>
#include <QCheckBox>
#include <QComboBox>
#include <QEvent>
#include <QGraphicsEffect>
#include <QGuiApplication>
#include <QHash>
#include <QLineEdit>
#include <QMenu>
#include <QPainter>
#include <QPainterPath>
#include <QPlainTextEdit>
#include <QPushButton>
#include <QRadioButton>
#include <QScreen>
#include <QScrollBar>
#include <QSet>
#include <QVector>
#include <QStyle>
#include <QWheelEvent>

#include <cmath>

#ifdef Q_OS_WIN
#include <windows.h>
#include <dwmapi.h>
#endif

namespace modern
{
static bool g_motion = true ;
static std::function< void( bool ) > g_saveMotion ;

bool motionEnabled()
{
	return g_motion ;
}

void setMotion( bool enabled,std::function< void( bool ) > save )
{
	g_motion     = enabled ;
	g_saveMotion = std::move( save ) ;
}

void toggleMotion( bool enabled )
{
	g_motion = enabled ;

	if( g_saveMotion ){

		g_saveMotion( enabled ) ;
	}
}

QColor blend( const QColor& a,const QColor& b,qreal t )
{
	auto mix = [ t ]( qreal x,qreal y ){ return x + ( y - x ) * t ; } ;

	return QColor::fromRgbF( mix( a.redF(),b.redF() ),
				 mix( a.greenF(),b.greenF() ),
				 mix( a.blueF(),b.blueF() ),
				 mix( a.alphaF(),b.alphaF() ) ) ;
}

int frameInterval()
{
	auto screen = QGuiApplication::primaryScreen() ;

	return screen ? qBound( 6,static_cast< int >( 1000 / qMax( 30.0,screen->refreshRate() ) ),16 ) : 16 ;
}

namespace
{
	// One timer moves everything, it only runs while there is something to move.
	class Clock : public QObject
	{
	public:
		Clock() : QObject( qApp )
		{
			m_timer.setTimerType( Qt::PreciseTimer ) ;

			QObject::connect( &m_timer,&QTimer::timeout,this,[ this ](){ this->tick() ; } ) ;
		}
		static QPointer< Clock >& instance()
		{
			static QPointer< Clock > clock ;

			return clock ;
		}
		static Clock& get()
		{
			auto& clock = instance() ;

			if( !clock ){

				clock = new Clock() ;
			}

			return *clock ;
		}
		static void removeIfAlive( Ease * e )
		{
			if( auto clock = instance() ){

				clock->remove( e ) ;
			}
		}
		void add( Ease * e )
		{
			if( !m_moving.contains( e ) ){

				m_moving.append( e ) ;
			}

			if( !m_timer.isActive() ){

				m_elapsed.start() ;
				m_timer.start( frameInterval() ) ;
			}
		}
		void remove( Ease * e )
		{
			// Never shrinks while tick() walks over it
			for( int i = 0 ; i < m_moving.size() ; i++ ){

				if( m_moving[ i ] == e ){

					m_moving[ i ] = nullptr ;
				}
			}
		}
	private:
		void tick()
		{
			auto ms = qMin( 34.0,m_elapsed.nsecsElapsed() / 1000000.0 ) ;

			m_elapsed.start() ;

			auto count = m_moving.size() ;

			for( int i = 0 ; i < count ; i++ ){

				auto e = m_moving[ i ] ;

				if( e && !e->step( ms ) && m_moving[ i ] == e ){

					m_moving[ i ] = nullptr ;
				}
			}

			m_moving.removeAll( nullptr ) ;

			if( m_moving.isEmpty() ){

				m_timer.stop() ;
			}
		}
		QTimer m_timer ;
		QElapsedTimer m_elapsed ;
		QVector< Ease * > m_moving ;
	} ;
}

Ease::Ease( QObject * parent,int duration,std::function< void() > changed ) :
	QObject( parent ),m_changed( std::move( changed ) ),m_duration( duration )
{
}

Ease::~Ease()
{
	this->stop() ;
}

void Ease::setCurve( const QEasingCurve& e )
{
	m_curve = e ;
}

void Ease::whenDone( std::function< void() > e )
{
	m_done = std::move( e ) ;
}

void Ease::to( qreal target )
{
	if( !motionEnabled() ){

		if( !m_running && qFuzzyCompare( target + 1,m_value + 1 ) && qFuzzyCompare( target + 1,m_target + 1 ) ){

			return ;
		}

		QPointer< Ease > self( this ) ;

		this->set( target ) ;

		if( self && m_done ){

			auto e = m_done ;

			e() ;
		}

		return ;
	}

	if( qFuzzyCompare( target + 1,m_target + 1 ) ){

		return ;
	}

	m_from    = m_value ;
	m_target  = target ;
	m_elapsed = 0 ;

	if( !m_running ){

		m_running = true ;

		Clock::get().add( this ) ;
	}
}

void Ease::set( qreal value,bool tell )
{
	this->stop() ;

	m_target = value ;
	m_value  = value ;

	if( tell ){

		m_changed() ;
	}
}

void Ease::stop()
{
	if( m_running ){

		m_running = false ;

		Clock::removeIfAlive( this ) ;
	}
}

bool Ease::step( qreal ms )
{
	m_elapsed += ms ;

	auto done = !motionEnabled() || m_duration <= 0 || m_elapsed >= m_duration ;

	m_value = done ? m_target : m_from + ( m_target - m_from ) * m_curve.valueForProgress( m_elapsed / m_duration ) ;

	if( done ){

		m_running = false ;
	}

	QPointer< Ease > self( this ) ;

	m_changed() ;

	if( self && done && !m_running && m_done ){

		auto e = m_done ;

		e() ;
	}

	return self && m_running ;
}

namespace
{
	QPixmap tinted( const QPixmap& e,const QColor& color )
	{
		auto m = e ;

		QPainter p( &m ) ;

		p.setCompositionMode( QPainter::CompositionMode_SourceIn ) ;
		p.fillRect( QRectF( QPointF(),QSizeF( m.size() ) / m.devicePixelRatio() ),color ) ;

		return m ;
	}

	QColor clear( QColor c )
	{
		c.setAlphaF( 0 ) ;

		return c ;
	}

	bool rightToLeft( const QWidget * w )
	{
		return w->layoutDirection() == Qt::RightToLeft ;
	}

	void animateOrSnap( Ease * e,const QWidget& w,qreal to )
	{
		auto win = w.window() ;

		if( w.isVisible() && ( !win || !win->isMinimized() ) ){

			e->to( to ) ;
		}else{
			e->set( to ) ;
		}
	}

	bool g_keyboard = false ;

	// Keyboard users need to see where they are, mouse users do not. The reason alone is not
	// enough: Qt also "tabs" on its own when the focused widget gets disabled.
	bool fromKeyboard( Qt::FocusReason e )
	{
		if( !g_keyboard ){

			return false ;
		}

		return e == Qt::TabFocusReason || e == Qt::BacktabFocusReason || e == Qt::ShortcutFocusReason ;
	}

	// Paints push buttons, switches and radio buttons, and knows how far along each state is.
	class ButtonMotion : public QObject
	{
	public:
		ButtonMotion( QAbstractButton * b ) : QObject( b ),m_button( *b )
		{
			auto update = [ b ](){ b->update() ; } ;

			m_hover   = new Ease( this,quick,update ) ;
			m_press   = new Ease( this,quick - 30,update ) ;
			m_check   = new Ease( this,steady,update ) ;
			m_focus   = new Ease( this,quick,update ) ;
			m_enabled = new Ease( this,steady,update ) ;

			m_check->set( this->checked() ) ;

			if( auto box = qobject_cast< QCheckBox * >( b ) ){

#if QT_VERSION >= QT_VERSION_CHECK( 6,7,0 )
				auto changed = &QCheckBox::checkStateChanged ;
#else
				auto changed = &QCheckBox::stateChanged ;
#endif
				QObject::connect( box,changed,this,[ this ](){ this->move( m_check,this->checked() ) ; } ) ;
			}
			m_enabled->set( b->isEnabled() ) ;

			QObject::connect( b,&QAbstractButton::toggled,this,[ this ](){

				this->move( m_check,this->checked() ) ;
			} ) ;

			QObject::connect( b,&QAbstractButton::pressed,this,[ this ](){ this->move( m_press,1 ) ; } ) ;
			QObject::connect( b,&QAbstractButton::released,this,[ this ](){ this->move( m_press,0 ) ; } ) ;

			b->installEventFilter( this ) ;
		}
		bool eventFilter( QObject *,QEvent * e ) override
		{
			switch( e->type() ){

			case QEvent::Enter :

				this->move( m_hover,m_button.isEnabled() ) ;
				break ;

			case QEvent::Leave :

				this->move( m_hover,0 ) ;
				break ;

			case QEvent::Hide :

				m_hover->set( 0 ) ;
				m_press->set( 0 ) ;
				break ;

			case QEvent::FocusIn :

				this->move( m_focus,fromKeyboard( static_cast< QFocusEvent * >( e )->reason() ) ) ;
				break ;

			case QEvent::FocusOut :

				this->move( m_focus,0 ) ;
				break ;

			case QEvent::EnabledChange :

				this->move( m_enabled,m_button.isEnabled() ) ;

				if( !m_button.isEnabled() ){

					this->move( m_hover,0 ) ;

				}else if( m_button.underMouse() ){

					this->move( m_hover,1 ) ;
				}

				break ;

			case QEvent::Paint :

				this->paint() ;
				return true ;

			default :
				break ;
			}

			return false ;
		}
	private:
		qreal checked() const
		{
			auto box = qobject_cast< const QCheckBox * >( &m_button ) ;

			if( box && box->checkState() == Qt::PartiallyChecked ){

				return 0.5 ;
			}

			return m_button.isChecked() ;
		}
		void move( Ease * e,qreal to )
		{
			animateOrSnap( e,m_button,to ) ;
		}
		QColor enabled( const QColor& color ) const
		{
			const auto& t = tokens() ;

			return blend( t.disabled,color,m_enabled->value() ) ;
		}
		void paint()
		{
			QPainter p( &m_button ) ;

			p.setRenderHint( QPainter::Antialiasing ) ;
			p.setRenderHint( QPainter::SmoothPixmapTransform ) ;

			if( qobject_cast< QCheckBox * >( &m_button ) ){

				this->paintSwitch( p ) ;

			}else if( qobject_cast< QRadioButton * >( &m_button ) ){

				this->paintRadio( p ) ;
			}else{
				this->paintButton( p ) ;
			}
		}
		void paintButton( QPainter& p )
		{
			const auto& t = tokens() ;

			auto kind  = m_button.property( "modern" ).toString() ;
			auto hover = m_hover->value() ;
			auto press = m_press->value() ;
			auto check = m_check->value() ;
			auto on    = m_enabled->value() ;
			auto chip  = kind == "chip" ;
			auto nav   = kind == "nav" ;

			auto push    = qobject_cast< QPushButton * >( &m_button ) ;
			auto hasMenu = m_button.property( "hasMenu" ).toBool() || ( push && push->menu() ) ;

			if( kind.isEmpty() && push ){

				// Plain buttons of message boxes and file dialogs
				if( push->isFlat() ){

					kind = "ghost" ;

				}else if( push->isDefault() ){

					kind = "primary" ;
				}
			}

			auto background = blend( blend( t.field,t.hover,hover ),t.border,press ) ;
			auto border     = t.border ;
			auto text       = t.text ;

			if( kind == "primary" ){

				background = blend( t.field,blend( blend( t.accent,t.accentHover,hover ),t.accent,press ),on ) ;
				border     = blend( t.border,background,on ) ;
				text       = t.accentText ;

			}else if( kind == "danger" ){

				background = blend( blend( t.field,blend( t.field,t.danger,t.dark ? 0.16 : 0.10 ),hover ),t.border,press ) ;
				border     = blend( t.border,t.danger,0.45 * hover ) ;
				text       = t.danger ;

			}else if( kind == "ghost" || kind == "icon" ){

				background = blend( clear( t.hover ),t.hover,qMax( hover,check ) ) ;
				border     = clear( t.border ) ;
				text       = blend( t.muted,t.text,qMax( hover,check ) ) ;

			}else if( chip ){

				background = blend( blend( clear( t.hover ),t.hover,hover ),t.text,check ) ;
				border     = blend( t.border,t.text,check ) ;
				text       = blend( this->enabled( blend( t.muted,t.text,hover ) ),t.window,check ) ;

			}else if( nav ){

				// The sidebar draws the background of the current page
				background = blend( clear( t.hover ),t.hover,0.6 * hover * ( 1 - check ) ) ;
				border     = clear( t.border ) ;
				text       = blend( blend( t.muted,t.text,0.7 * hover ),t.text,check ) ;
			}

			if( !chip ){

				text = this->enabled( text ) ;
			}

			QRectF r( m_button.rect() ) ;

			// Same distance on every button: about a pixel and a half on each side
			if( !hasMenu ){

				auto scale = 1 - press * 3.0 / qMax( 60.0,r.width() ) ;

				p.translate( r.center() ) ;
				p.scale( scale,scale ) ;
				p.translate( -r.center() ) ;
			}

			auto box    = r.adjusted( 0.5,0.5,-0.5,-0.5 ) ;
			auto radius = chip ? box.height() / 2 : 10.0 ;

			p.setPen( QPen( border,1 ) ) ;

			if( kind == "primary" && on > 0.05 ){

				QLinearGradient g( box.topLeft(),box.bottomLeft() ) ;
				g.setColorAt( 0.0,blend( background,Qt::white,0.10 * on ) ) ;
				g.setColorAt( 0.55,background ) ;
				g.setColorAt( 1.0,blend( background,Qt::black,0.08 * on ) ) ;
				p.setBrush( g ) ;
			}else{
				p.setBrush( background ) ;
			}

			p.drawRoundedRect( box,radius,radius ) ;

			// Subtle inner top specular catch for tactile hardware depth
			if( kind == "primary" && on > 0.2 ){

				QColor catchColor( 255,255,255,qRound( 54 * on ) ) ;
				p.setPen( QPen( catchColor,1 ) ) ;
				p.setBrush( Qt::NoBrush ) ;
				p.drawRoundedRect( box.adjusted( 1.0,1.0,-1.0,-1.0 ),qMax( 0.0,radius - 1.0 ),qMax( 0.0,radius - 1.0 ) ) ;
			}else if( t.dark && ( kind.isEmpty() || kind == "secondary" || kind == "danger" ) && on > 0.2 ){

				QColor sheen( 255,255,255,qRound( ( 14 + 10 * hover ) * on ) ) ;
				p.setPen( QPen( sheen,1 ) ) ;
				p.drawLine( QPointF( box.left() + radius * 0.7,box.top() + 1.0 ),
					    QPointF( box.right() - radius * 0.7,box.top() + 1.0 ) ) ;
			}

			if( m_focus->value() > 0 ){

				auto ring = kind == "primary" ? t.text : t.accent ;

				ring.setAlphaF( m_focus->value() ) ;

				p.setPen( QPen( ring,2 ) ) ;
				p.setBrush( Qt::NoBrush ) ;
				p.drawRoundedRect( box.adjusted( 0.5,0.5,-0.5,-0.5 ),radius - 0.5,radius - 0.5 ) ;
			}

			auto content = r.adjusted( nav ? 10 : 8,0,nav ? -10 : -8,0 ) ;
			auto rtl     = rightToLeft( &m_button ) ;

			if( hasMenu ){

				constexpr int size = 14 ;

				auto arrow = pixmap( "chevron-ui",this->enabled( t.muted ),size ) ;

				QPointF c( rtl ? r.left() + 18 : r.right() - 18,r.center().y() ) ;

				p.save() ;
				p.translate( c ) ;
				p.rotate( 180 * press ) ;
				p.drawPixmap( QPointF( -size / 2.0,-size / 2.0 ),arrow ) ;
				p.restore() ;

				content.adjust( rtl ? 18 : 0,0,rtl ? 0 : -18,0 ) ;
			}

			this->paintContent( p,content,text,nav ) ;
		}
		void paintContent( QPainter& p,const QRectF& r,const QColor& color,bool nav )
		{
			const auto& t = tokens() ;

			auto rtl  = rightToLeft( &m_button ) ;
			auto font = m_button.font() ;

			if( nav && m_button.isChecked() ){

				font.setWeight( QFont::DemiBold ) ;
			}

			QFontMetricsF metrics( font ) ;

			auto name = m_button.property( "iconName" ).toString() ;
			auto size = nav ? 20.0 : 18.0 ;

			QPixmap image ;

			if( !name.isEmpty() ){

				auto c = nav ? blend( color,t.accent,m_check->value() ) : color ;

				const auto mask = pixmap( name,Qt::black,static_cast< int >( size ) ) ;
				if( mask.cacheKey() != m_maskKey || c != m_tint ){

					m_maskKey = mask.cacheKey() ;
					m_tint = c ;
					m_tintedIcon = mask.isNull() ? QPixmap() : tinted( mask,c ) ;
				}
				image = m_tintedIcon ;

			}else if( !m_button.icon().isNull() ){

				auto mode = m_button.isEnabled() ? QIcon::Normal : QIcon::Disabled ;

#if QT_VERSION >= QT_VERSION_CHECK( 6,0,0 )
				image = m_button.icon().pixmap( m_button.iconSize(),m_button.devicePixelRatioF(),mode ) ;
#else
				image = m_button.icon().pixmap( m_button.iconSize(),mode ) ;
#endif
				size  = image.width() / image.devicePixelRatio() ;
			}

			const auto badgeOn    = m_button.property( prop::badge ).toBool() ;
			const auto badgeAlpha = badgeOn ? qBound( 0.0,m_button.property( prop::badge ).toReal(),1.0 ) : 0.0 ;
			const auto count      = m_button.property( prop::badgeCount ).toInt() ;
			const auto showPill   = nav && badgeOn && m_button.width() > 100 && count > 1 ;

			const auto shortcutHint = nav ? m_button.property( "shortcutHint" ).toString() : QString() ;
			const bool showShortcut = nav && !badgeOn && !shortcutHint.isEmpty() && m_button.width() > 140 ;

			auto pillFont = font ;
			pillFont.setPointSizeF( qMax( 8.0,font.pointSizeF() - 1.5 ) ) ;
			pillFont.setWeight( QFont::DemiBold ) ;
			QFontMetricsF pillMetrics( pillFont ) ;
			const auto countText = showPill ? QString::number( count ) : QString() ;
			const auto pillW     = showPill ? qMax( 20.0,pillMetrics.size( Qt::TextSingleLine,countText ).width() + 12.0 ) : 0.0 ;
			const auto keyW      = showShortcut ? ( pillMetrics.size( Qt::TextSingleLine,shortcutHint ).width() + 12.0 ) : 0.0 ;
			const qreal pillH    = 18.0 ;

			auto hasIcon = !image.isNull() ;
			auto text    = m_button.text().trimmed() ;
			auto space   = hasIcon && !text.isEmpty() ? ( nav ? 12.0 : 8.0 ) : 0.0 ;
			auto taken   = ( hasIcon ? size : 0 ) + space ;
			auto reserve = ( nav && badgeOn && m_button.width() > 100 )
					       ? ( showPill ? pillW + 8.0 : 14.0 )
					       : ( showShortcut ? keyW + 8.0 : 0.0 ) ;
			auto avail   = qMax( 0.0,( nav ? r.width() - reserve : r.width() + 1.0 ) - taken ) ;

			if( metrics.size( Qt::TextHideMnemonic,text ).width() > avail ){

				text = metrics.elidedText( text,Qt::ElideRight,avail,Qt::TextHideMnemonic ) ;
			}

			auto width = taken + metrics.size( Qt::TextHideMnemonic,text ).width() ;
			auto left  = nav ? 0.0 : qMax( 0.0,( r.width() - width ) / 2 ) ;

			auto at = [ & ]( qreal offset,qreal w ){

				return rtl ? r.right() - left - offset - w : r.left() + left + offset ;
			} ;

			if( hasIcon ){

				auto height = image.height() / image.devicePixelRatio() ;

				p.drawPixmap( QPointF( at( 0,size ),r.center().y() - height / 2 ),image ) ;
			}

			if( !text.isEmpty() ){

				auto c = color ;

				if( nav ){

					// Disappears while the sidebar folds to icons only
					c.setAlphaF( c.alphaF() * qBound( 0.0,( m_button.width() - 60 ) / 90.0,1.0 ) ) ;
				}

				QRectF place( at( taken,width - taken + 1 ),r.top(),width - taken + 1,r.height() ) ;

				const int flags = Qt::AlignVCenter | ( rtl ? Qt::AlignRight : Qt::AlignLeft ) | Qt::TextHideMnemonic | Qt::TextSingleLine | ( nav ? 0 : Qt::TextDontClip ) ;

				p.setFont( font ) ;
				p.setPen( c ) ;
				p.drawText( place,flags,text ) ;
			}

			if( showShortcut ){

				const qreal keyAlpha = qBound( 0.0,( m_button.width() - 140 ) / 60.0,1.0 ) ;
				const qreal kx = rtl ? r.left() : r.right() - keyW ;
				const QRectF keyRect( kx,r.center().y() - pillH / 2.0,keyW,pillH ) ;

				auto bg = t.field ;
				bg.setAlphaF( keyAlpha ) ;
				auto bd = t.border ;
				bd.setAlphaF( keyAlpha ) ;
				auto fg = t.muted ;
				fg.setAlphaF( keyAlpha ) ;

				p.setPen( QPen( bd,1.0 ) ) ;
				p.setBrush( bg ) ;
				p.drawRoundedRect( keyRect.adjusted( 0.5,0.5,-0.5,-0.5 ),5.0,5.0 ) ;
				p.setFont( pillFont ) ;
				p.setPen( fg ) ;
				p.drawText( keyRect,Qt::AlignCenter,shortcutHint ) ;
			}

			if( badgeOn && badgeAlpha > 0 ){

				auto c = t.accent ;

				c.setAlphaF( badgeAlpha ) ;

				p.setPen( Qt::NoPen ) ;
				p.setBrush( c ) ;

				if( showPill ){

					const qreal pillX = rtl ? r.left() + 2.0 : r.right() - 2.0 - pillW ;
					QRectF pillRect( pillX,r.center().y() - pillH / 2.0,pillW,pillH ) ;

					p.drawRoundedRect( pillRect,pillH / 2.0,pillH / 2.0 ) ;

					auto tc = t.accentText ;
					tc.setAlphaF( tc.alphaF() * badgeAlpha ) ;

					p.setFont( pillFont ) ;
					p.setPen( tc ) ;
					p.drawText( pillRect,Qt::AlignCenter,countText ) ;
				}else{

					auto compact = nav && m_button.width() <= 100 ;

					QPointF where( compact ? r.left() + 19 : r.right() - 6,
						       !nav ? r.top() + 6 : compact ? r.center().y() - 9 : r.center().y() ) ;

					if( rtl ){

						where.setX( r.left() + r.right() - where.x() ) ;
					}

					p.drawEllipse( where,3.5 * badgeAlpha,3.5 * badgeAlpha ) ;
				}
			}
		}
		void paintLabel( QPainter& p,qreal indicator )
		{
			const auto& t = tokens() ;

			auto rtl  = rightToLeft( &m_button ) ;
			auto r    = QRectF( m_button.rect() ) ;
			auto skip = indicator + 10 ;

			r.adjust( rtl ? 0 : skip,0,rtl ? -skip : 0,0 ) ;

			auto text = m_button.fontMetrics().elidedText( m_button.text(),Qt::ElideRight,static_cast< int >( r.width() ) + 1,Qt::TextHideMnemonic ) ;

			p.setPen( this->enabled( blend( t.text,t.accent,m_focus->value() ) ) ) ;
			p.drawText( r,Qt::AlignVCenter | ( rtl ? Qt::AlignRight : Qt::AlignLeft ) | Qt::TextHideMnemonic,text ) ;
		}
		void paintSwitch( QPainter& p )
		{
			const auto& t = tokens() ;

			constexpr qreal w = 38 ;
			constexpr qreal h = 22 ;

			auto rtl = rightToLeft( &m_button ) ;
			auto on  = m_check->value() ;

			QRectF track( rtl ? m_button.width() - w : 0,( m_button.height() - h ) / 2.0,w,h ) ;

			auto off = t.switchOff ;

			off.setAlphaF( 0.55 + 0.2 * m_hover->value() ) ;

			auto color = blend( off,blend( t.accent,t.accentHover,m_hover->value() ),on ) ;

			color.setAlphaF( color.alphaF() * ( 0.45 + 0.55 * m_enabled->value() ) ) ;

			// Subtle warm glow behind active switches
			if( on > 0.05 && m_enabled->value() > 0.2 ){

				QColor halo = t.accent ;
				halo.setAlphaF( ( t.dark ? 0.20 : 0.14 ) * on * m_enabled->value() ) ;
				p.setPen( Qt::NoPen ) ;
				p.setBrush( halo ) ;
				p.drawRoundedRect( track.adjusted( -2.0,-2.0,2.0,2.0 ),h / 2 + 2.0,h / 2 + 2.0 ) ;
			}

			p.setPen( Qt::NoPen ) ;
			p.setBrush( color ) ;
			p.drawRoundedRect( track,h / 2,h / 2 ) ;

			// The knob is squeezed a little while it is held
			auto knob = 16 + 4 * m_press->value() ;
			auto x    = 3 + ( w - 6 - knob ) * ( rtl ? 1 - on : on ) ;

			const QRectF knobRect( track.left() + x,track.top() + 3,knob,16 ) ;

			// Soft knob contact shadow for tactile depth
			p.setBrush( QColor( 0,0,0,t.dark ? 70 : 48 ) ) ;
			p.drawRoundedRect( knobRect.translated( 0.0,1.0 ),8,8 ) ;

			auto knobColor = t.switchKnob ;
			knobColor.setAlphaF( knobColor.alphaF() * ( 150 + 105 * m_enabled->value() ) / 255.0 ) ;

			p.setBrush( knobColor ) ;
			p.drawRoundedRect( knobRect,8,8 ) ;

			if( m_focus->value() > 0 ){

				auto ring = t.text ;

				ring.setAlphaF( m_focus->value() ) ;

				p.setPen( QPen( ring,1.5 ) ) ;
				p.setBrush( Qt::NoBrush ) ;
				p.drawRoundedRect( track.adjusted( 0.75,0.75,-0.75,-0.75 ),h / 2,h / 2 ) ;
			}

			this->paintLabel( p,w ) ;
		}
		void paintRadio( QPainter& p )
		{
			const auto& t = tokens() ;

			constexpr qreal size = 20 ;

			QPointF c( rightToLeft( &m_button ) ? m_button.width() - size / 2 : size / 2,m_button.height() / 2.0 ) ;

			auto on = m_check->value() ;

			p.setPen( QPen( this->enabled( blend( blend( t.border,t.muted,m_hover->value() ),t.accent,qMax( on,m_focus->value() ) ) ),2 ) ) ;
			p.setBrush( t.field ) ;
			p.drawEllipse( c,size / 2 - 1,size / 2 - 1 ) ;

			if( on > 0 ){

				p.setPen( Qt::NoPen ) ;
				p.setBrush( this->enabled( t.accent ) ) ;
				p.drawEllipse( c,5 * on,5 * on ) ;
			}

			this->paintLabel( p,size ) ;
		}
		QAbstractButton& m_button ;
		qint64 m_maskKey = 0 ;
		QColor m_tint ;
		QPixmap m_tintedIcon ;
		Ease * m_hover ;
		Ease * m_press ;
		Ease * m_check ;
		Ease * m_focus ;
		Ease * m_enabled ;
	} ;

	// Draws the border of inputs on top of what the stylesheet painted
	class InputMotion : public QObject
	{
	public:
		InputMotion( QWidget * w ) : QObject( w ),m_widget( *w )
		{
			auto update = [ w ](){ w->update() ; } ;

			m_hover = new Ease( this,quick,update ) ;
			m_focus = new Ease( this,steady - 40,update ) ;

			m_focus->set( w->hasFocus() ) ;

			w->installEventFilter( this ) ;
		}
		bool eventFilter( QObject *,QEvent * e ) override
		{
			auto bare = m_widget.property( "modern" ).toString() == "bare" ;

			switch( e->type() ){

			case QEvent::Enter :

				if( !bare ){

					animateOrSnap( m_hover,m_widget,m_widget.isEnabled() ) ;
				}
				break ;

			case QEvent::Leave :

				if( !bare ){

					animateOrSnap( m_hover,m_widget,0 ) ;
				}
				break ;

			case QEvent::Hide :

				m_hover->set( 0 ) ;
				break ;

			case QEvent::EnabledChange :

				if( !m_widget.isEnabled() ){

					animateOrSnap( m_hover,m_widget,0 ) ;
				}
				break ;

			case QEvent::FocusIn :

				if( !bare ){

					animateOrSnap( m_focus,m_widget,1 ) ;
				}
				break ;

			case QEvent::FocusOut :

				if( !bare ){

					animateOrSnap( m_focus,m_widget,0 ) ;
				}
				break ;

			case QEvent::Paint :

				if( m_painting ){

					break ;
				}

				m_painting = true ;

				QCoreApplication::sendEvent( &m_widget,e ) ;

				m_painting = false ;

				this->paint() ;

				return true ;

			default :
				break ;
			}

			return false ;
		}
	private:
		void paint()
		{
			auto bare = m_widget.property( "modern" ).toString() == "bare" ;
			auto box  = qobject_cast< QComboBox * >( &m_widget ) ;
			auto ring = !bare && ( m_hover->value() > 0 || m_focus->value() > 0 ) ;

			if( !box && !ring ){

				return ;
			}

			const auto& t = tokens() ;

			QPainter p( &m_widget ) ;

			if( box ){

				auto arrow = pixmap( "chevron-ui",box->isEnabled() ? t.muted : t.disabled,16 ) ;
				auto x     = rightToLeft( box ) ? 7.0 : box->width() - 23.0 ;
				auto y     = ( box->height() - 16.0 ) / 2.0 ;

				p.drawPixmap( QPointF( x,y ),arrow ) ;
			}

			if( ring ){

				auto color = blend( t.muted,t.accent,m_focus->value() ) ;

				color.setAlphaF( qMax( 0.45 * m_hover->value(),m_focus->value() ) ) ;

				p.setRenderHint( QPainter::Antialiasing ) ;
				p.setPen( QPen( color,1 ) ) ;
				p.drawRoundedRect( QRectF( m_widget.rect() ).adjusted( 0.5,0.5,-0.5,-0.5 ),10,10 ) ;
			}
		}
		QWidget& m_widget ;
		Ease * m_hover ;
		Ease * m_focus ;
		bool m_painting = false ;
	} ;

	// A wheel notch glides instead of jumping. Touchpads already do this on their own.
	class ScrollMotion : public QObject
	{
	public:
		ScrollMotion( QAbstractScrollArea * area ) : QObject( area ),m_area( *area )
		{
			m_scroll = new Ease( this,steady + 40,[ this ](){

				m_moving = true ;

				m_area.verticalScrollBar()->setValue( qRound( m_scroll->value() ) ) ;

				m_moving = false ;
			} ) ;

			QObject::connect( area->verticalScrollBar(),&QScrollBar::valueChanged,this,[ this ](){

				// Somebody else scrolls: dragging the bar, the keyboard, the app itself
				if( !m_moving ){

					m_scroll->stop() ;
				}
			} ) ;

			area->viewport()->installEventFilter( this ) ;
		}
		bool eventFilter( QObject *,QEvent * e ) override
		{
			if( e->type() != QEvent::Wheel ){

				return false ;
			}

			auto w   = static_cast< QWheelEvent * >( e ) ;
			auto bar = m_area.verticalScrollBar() ;
			auto y   = w->angleDelta().y() ;

			auto view = qobject_cast< QAbstractItemView * >( &m_area ) ;

			auto perPixel = !view || view->verticalScrollMode() == QAbstractItemView::ScrollPerPixel ;

			if( !perPixel || w->modifiers() != Qt::NoModifier || y == 0 || y % 120 || !motionEnabled() || bar->maximum() == bar->minimum() ){

				return false ;
			}

			auto running = m_scroll->running() ;
			auto now     = running ? m_scroll->target() : static_cast< qreal >( bar->value() ) ;

			auto next = qBound< qreal >( bar->minimum(),now - y / 120.0 * 96,bar->maximum() ) ;

			if( qFuzzyCompare( next + 1,now + 1 ) ){

				return running ;
			}

			if( !running ){

				m_scroll->set( bar->value() ) ;
			}

			m_scroll->to( next ) ;

			e->accept() ;

			return true ;
		}
	private:
		QAbstractScrollArea& m_area ;
		Ease * m_scroll ;
		bool m_moving = false ;
	} ;

	class PopupFade : public QObject
	{
	public:
		PopupFade( QWidget * w ) : QObject( w ),m_target( w )
		{
			m_ease = new Ease( this,quick,[ this ](){

				if( m_target ){

					m_target->setWindowOpacity( m_ease->value() ) ;
				}
			} ) ;
		}
		void run()
		{
			m_ease->set( 0 ) ;
			m_ease->to( 1 ) ;
		}
		void resetOpaque()
		{
			m_ease->set( 1,false ) ;

			if( m_target ){

				m_target->setWindowOpacity( 1.0 ) ;
			}
		}
	private:
		QPointer< QWidget > m_target ;
		Ease * m_ease ;
	} ;

	QHash< QWidget *,QPointer< PopupFade > > g_popupFades ;

	// Menus, dropdown lists and tooltips fade in with round corners
	void popupShown( QWidget * w )
	{
#ifdef Q_OS_WIN
		const int round = w->windowType() == Qt::ToolTip ? 3 : 2 ;

		// 33: DWMWA_WINDOW_CORNER_PREFERENCE, unknown before Windows 11
		DwmSetWindowAttribute( reinterpret_cast< HWND >( w->winId() ),33,&round,sizeof( round ) ) ;
#endif
		auto fade = g_popupFades.value( w ).data() ;

		if( !motionEnabled() ){

			if( fade ){

				fade->resetOpaque() ;
			}else if( w->windowOpacity() < 1.0 ){

				w->setWindowOpacity( 1.0 ) ;
			}

			return ;
		}

		if( !fade ){

			fade = new PopupFade( w ) ;
			g_popupFades.insert( w,fade ) ;

			QObject::connect( w,&QObject::destroyed,[ w ](){ g_popupFades.remove( w ) ; } ) ;
		}

		fade->run() ;
	}

	class WindowStateWatcher : public QObject
	{
	public:
		WindowStateWatcher( QWidget * target,std::function< void() > onChange ) :
			QObject( target ),m_target( target ),m_onChange( std::move( onChange ) )
		{
			target->installEventFilter( this ) ;
			this->hookWindow() ;
		}
		bool eventFilter( QObject * o,QEvent * e ) override
		{
			if( o == m_target && ( e->type() == QEvent::ParentChange || e->type() == QEvent::Show ) ){

				this->hookWindow() ;
				m_onChange() ;

			}else if( o == m_window && ( e->type() == QEvent::WindowStateChange || e->type() == QEvent::Show ) ){

				m_onChange() ;
			}

			return false ;
		}
	private:
		void hookWindow()
		{
			auto win = m_target ? m_target->window() : nullptr ;

			if( win == m_target ){

				win = nullptr ;
			}

			if( win != m_window ){

				if( m_window ){

					m_window->removeEventFilter( this ) ;
				}

				m_window = win ;

				if( m_window ){

					m_window->installEventFilter( this ) ;
				}
			}
		}
		QWidget * m_target ;
		QPointer< QWidget > m_window ;
		std::function< void() > m_onChange ;
	} ;

	class Motion : public QObject
	{
	public:
		using QObject::QObject ;

		bool eventFilter( QObject * o,QEvent * e ) override
		{
			if( e->type() == QEvent::Polish ){

				if( o->isWidgetType() ){

					this->attach( static_cast< QWidget * >( o ) ) ;
				}

			}else if( e->type() == QEvent::Show ){

				if( o->isWidgetType() ){

					auto w    = static_cast< QWidget * >( o ) ;
					auto type = w->windowType() ;

					if( w->isWindow() && ( type == Qt::Popup || type == Qt::ToolTip ) ){

						popupShown( w ) ;
					}
				}

			}else if( e->type() == QEvent::KeyPress || e->type() == QEvent::ShortcutOverride ){

				g_keyboard = true ;

			}else if( e->type() == QEvent::MouseButtonPress ){

				g_keyboard = false ;

			}else if( e->type() == QEvent::Wheel ){

				// Scrolling a page must not change the value of a box that happens to be under the mouse
				auto box = qobject_cast< QComboBox * >( o ) ;

				if( box && !box->hasFocus() ){

					e->ignore() ;

					return true ;
				}
			}

			return false ;
		}
	private:
		void attach( QWidget * w )
		{
			if( m_known.contains( w ) ){

				return ;
			}

			if( qobject_cast< QPushButton * >( w ) || qobject_cast< QCheckBox * >( w ) || qobject_cast< QRadioButton * >( w ) ){

				new ButtonMotion( static_cast< QAbstractButton * >( w ) ) ;

			}else if( qobject_cast< QLineEdit * >( w ) ){

				auto inside = qobject_cast< QComboBox * >( w->parentWidget() ) || qobject_cast< QAbstractItemView * >( w->parentWidget() ) ;

				if( inside ){

					return ;
				}

				new InputMotion( w ) ;

			}else if( qobject_cast< QComboBox * >( w ) ){

				if( w->focusPolicy() == Qt::WheelFocus ){

					// The wheel would give it the focus before it is asked
					w->setFocusPolicy( Qt::StrongFocus ) ;
				}

				new InputMotion( w ) ;

			}else if( auto area = qobject_cast< QAbstractScrollArea * >( w ) ){

				// This one scrolls by lines
				if( qobject_cast< QPlainTextEdit * >( w ) ){

					return ;
				}

				new ScrollMotion( area ) ;
			}else{
				return ;
			}

			m_known.insert( w ) ;

			QObject::connect( w,&QObject::destroyed,this,[ this,w ](){ m_known.remove( w ) ; } ) ;
		}
		QSet< QObject * > m_known ;
	} ;

	class RevealEffect : public QGraphicsEffect
	{
	public:
		RevealEffect( QWidget * w,int distance,int duration ) : m_distance( distance )
		{
			m_ease = new Ease( this,duration,[ this ](){ this->update() ; } ) ;

			w->setGraphicsEffect( this ) ;

			QPointer< QWidget > target( w ) ;

			// Removing the effect deletes the animation that just ended: not from inside of it
			m_ease->whenDone( [ this,target ](){

				QTimer::singleShot( 0,this,[ this,target ](){

					if( target && target->graphicsEffect() == this ){

						target->setGraphicsEffect( nullptr ) ;
					}
				} ) ;
			} ) ;

			m_ease->to( 1 ) ;
		}
	protected:
		void draw( QPainter * p ) override
		{
			auto v = m_ease->value() ;

			QPoint offset ;

			auto image = this->sourcePixmap( Qt::LogicalCoordinates,&offset,QGraphicsEffect::NoPad ) ;

			p->save() ;
			p->setOpacity( v ) ;
			p->drawPixmap( QPointF( offset ) + QPointF( 0,( 1 - v ) * m_distance ),image ) ;
			p->restore() ;
		}
	private:
		int m_distance ;
		Ease * m_ease ;
	} ;
}

void installMotion( QApplication& app )
{
	app.installEventFilter( new Motion( &app ) ) ;
}

void reveal( QWidget * w,int distance,int duration )
{
	if( !w ){

		return ;
	}

	if( motionEnabled() ){

		new RevealEffect( w,distance,duration ) ;

	}else if( dynamic_cast< RevealEffect * >( w->graphicsEffect() ) ){

		w->setGraphicsEffect( nullptr ) ;
	}
}

void revealPages( QTabWidget * tabs )
{
	QObject::connect( tabs,&QTabWidget::currentChanged,tabs,[ tabs ]( int i ){

		auto page = tabs->widget( i ) ;

		if( page && page->isVisible() ){

			reveal( page,8 ) ;
		}
	} ) ;
}

Collapsible::Collapsible( QWidget * content,int topMargin,QWidget * parent ) :
	QWidget( parent ),m_content( content ),m_margin( topMargin )
{
	content->setParent( this ) ;
	content->installEventFilter( this ) ;

	this->setSizePolicy( QSizePolicy::Preferred,QSizePolicy::Fixed ) ;

	m_open = new Ease( this,steady,[ this ](){

		this->setVisible( m_open->value() > 0 ) ;
		this->updateGeometry() ;
	} ) ;

	content->show() ;

	this->hide() ;
}

void Collapsible::setOpen( bool e )
{
	if( e ){

		this->show() ;
	}

	m_open->to( e ) ;
}

int Collapsible::contentHeight() const
{
	auto h = this->width() > 0 && m_content->hasHeightForWidth() ? m_content->heightForWidth( this->width() ) : m_content->sizeHint().height() ;

	return h + m_margin ;
}

QSize Collapsible::sizeHint() const
{
	return { m_content->sizeHint().width(),qRound( this->contentHeight() * m_open->value() ) } ;
}

QSize Collapsible::minimumSizeHint() const
{
	return { m_content->minimumSizeHint().width(),this->sizeHint().height() } ;
}

bool Collapsible::eventFilter( QObject *,QEvent * e )
{
	if( e->type() == QEvent::LayoutRequest ){

		this->updateGeometry() ;
	}

	return false ;
}

void Collapsible::resizeEvent( QResizeEvent * )
{
	auto h = this->contentHeight() - m_margin ;

	// Slides out from behind what is above it
	m_content->setGeometry( 0,this->height() - h,this->width(),h ) ;
}

void paintProgress( QPainter& p,const QRectF& r,qreal percent,qreal sweep,bool ltr )
{
	const auto& t = tokens() ;

	auto radius = r.height() / 2 ;

	p.save() ;
	p.setRenderHint( QPainter::Antialiasing ) ;
	p.setPen( Qt::NoPen ) ;

	QPainterPath path ;

	path.addRoundedRect( r,radius,radius ) ;

	p.setClipPath( path ) ;
	p.fillRect( r,t.hover ) ;

	auto mirrored = [ & ]( QRectF e ){

		if( !ltr ){

			e.moveRight( r.right() - ( e.left() - r.left() ) ) ;
		}

		return e ;
	} ;

	if( percent >= 0 ){

		if( percent > 0 ){

			auto done = r ;

			done.setWidth( qMax( r.height(),r.width() * percent / 100 ) ) ;

			auto filled = mirrored( done ) ;

			QLinearGradient fillGrad( ltr ? filled.topLeft() : filled.topRight(),
						  ltr ? filled.topRight() : filled.topLeft() ) ;
			fillGrad.setColorAt( 0.0,t.accent ) ;
			fillGrad.setColorAt( 1.0,blend( t.accent,Qt::white,0.16 ) ) ;

			p.setBrush( fillGrad ) ;
			p.drawRoundedRect( filled,radius,radius ) ;

			// Living specular shimmer glides smoothly across active determinate bars
			if( percent < 100 && motionEnabled() && filled.width() > 24.0 ){

				QPainterPath fillClip ;
				fillClip.addRoundedRect( filled,radius,radius ) ;
				p.save() ;
				p.setClipPath( fillClip,Qt::IntersectClip ) ;

				const qreal sheenW = qBound( 36.0,filled.width() * 0.35,96.0 ) ;
				QRectF sheen( filled.left() - sheenW + ( filled.width() + sheenW ) * sweep,
					      filled.top(),sheenW,filled.height() ) ;
				sheen = mirrored( sheen ) ;

				QLinearGradient sg( sheen.topLeft(),sheen.topRight() ) ;
				sg.setColorAt( 0.0,QColor( 255,255,255,0 ) ) ;
				sg.setColorAt( 0.5,QColor( 255,255,255,95 ) ) ;
				sg.setColorAt( 1.0,QColor( 255,255,255,0 ) ) ;
				p.fillRect( sheen,sg ) ;
				p.restore() ;
			}
		}
	}else{
		auto width = qMax( 60.0,r.width() * 0.3 ) ;

		QRectF part( r.left() - width + ( r.width() + width ) * sweep,r.top(),width,r.height() ) ;

		part = mirrored( part ) ;

		QLinearGradient g( part.topLeft(),part.topRight() ) ;

		g.setColorAt( 0,clear( t.accent ) ) ;
		g.setColorAt( 0.5,t.accent ) ;
		g.setColorAt( 1,clear( t.accent ) ) ;

		p.fillRect( part,g ) ;
	}

	p.restore() ;
}

Progress::Progress( QWidget * parent ) : QWidget( parent )
{
	this->setSizePolicy( QSizePolicy::Expanding,QSizePolicy::Fixed ) ;

	m_value = new Ease( this,350,[ this ](){ this->update() ; } ) ;
	m_timer = new QTimer( this ) ;

	m_timer->setTimerType( Qt::PreciseTimer ) ;

	QObject::connect( m_timer,&QTimer::timeout,this,[ this ](){

		if( this->window()->isMinimized() || !motionEnabled() ){

			// The next paint event starts it again
			m_timer->stop() ;

			return ;
		}

		m_sweep += qMin< qreal >( 50,m_clock.restart() ) / 1400 ;
		m_sweep -= std::floor( m_sweep ) ;

		this->update() ;
	} ) ;

	new WindowStateWatcher( this,[ this ](){ this->updateSweep() ; } ) ;
}

void Progress::setValue( double percent )
{
	m_busy = percent < 0 ;

	if( m_busy ){

		m_value->set( 0 ) ;
	}else{
		auto clamped = qMin( 100.0,percent ) ;

		if( clamped < m_value->target() || !this->isVisible() ){

			// Another file started
			m_value->set( clamped ) ;
		}else{
			m_value->to( clamped ) ;
		}
	}

	this->updateSweep() ;
	this->update() ;
}

void Progress::updateSweep()
{
	auto win = this->window() ;
	const bool activeDeterminate = !m_busy && m_value->target() > 0 && m_value->target() < 100 ;
	auto run = ( m_busy || activeDeterminate ) && this->isVisible() && motionEnabled() && ( !win || !win->isMinimized() ) ;

	if( run && !m_timer->isActive() ){

		m_clock.start() ;
		m_timer->start( frameInterval() ) ;

	}else if( !run ){

		m_timer->stop() ;
	}
}

QSize Progress::sizeHint() const
{
	return { 100,6 } ;
}

void Progress::paintEvent( QPaintEvent * )
{
	if( !m_timer->isActive() ){

		this->updateSweep() ;
	}

	QPainter p( this ) ;

	auto sweep = motionEnabled() ? m_sweep : 0.5 ;

	paintProgress( p,this->rect(),m_busy ? -1 : m_value->value(),sweep,!rightToLeft( this ) ) ;
}

void Progress::hideEvent( QHideEvent * )
{
	this->updateSweep() ;
}

void Progress::showEvent( QShowEvent * )
{
	this->updateSweep() ;
}
}
