/*
 *  Media Downloader Modern: presentation layer on top of Media Downloader.
 *  Licensed under GPLv2+, same as the rest of the project.
 */

#include "theme.h"
#include "widgets.h"
#include "motion.h"

#include <QAbstractItemModel>
#include <QApplication>
#include <QCheckBox>
#include <QClipboard>
#include <QHash>
#include <QPainter>
#include <QPointer>
#include <QRegularExpression>
#include <QSignalBlocker>
#include <QTimer>

#include <memory>

namespace modern
{
std::function< void() > later( QObject * parent,int ms,std::function< void() > f )
{
	auto timer = new QTimer( parent ) ;

	timer->setSingleShot( true ) ;
	timer->setInterval( ms ) ;

	QObject::connect( timer,&QTimer::timeout,parent,std::move( f ) ) ;

	QPointer< QTimer > timerPtr( timer ) ;

	return [ timerPtr ](){

		if( timerPtr && !timerPtr->isActive() ){

			timerPtr->start() ;
		}
	} ;
}

void onTableChange( QTableWidget * t,QObject * owner,const std::function< void() >& f )
{
	auto m = t->model() ;

	QObject::connect( m,&QAbstractItemModel::dataChanged,owner,f ) ;
	QObject::connect( m,&QAbstractItemModel::rowsInserted,owner,f ) ;
	QObject::connect( m,&QAbstractItemModel::rowsRemoved,owner,f ) ;
	QObject::connect( m,&QAbstractItemModel::modelReset,owner,f ) ;
}

void showTogether( QWidget * source,QWidget * target )
{
	QPointer< QWidget > src( source ) ;
	QPointer< QWidget > dst( target ) ;

	auto sync = [ src,dst ](){

		if( src && dst ){

			dst->setVisible( !src->isHidden() ) ;
		}
	} ;

	new Watch( source,{ QEvent::ShowToParent,QEvent::HideToParent },sync ) ;

	sync() ;
}

void compactAction( QWidget * page,QPushButton * button )
{
	const auto text = button->text() ;
	auto label = text ;
	label.replace( "&&","&" ) ;
	button->setAccessibleName( label ) ;
	if( button->toolTip().isEmpty() ){

		button->setToolTip( label ) ;
	}

	auto fit = [ page,button = QPointer< QPushButton >( button ),text ](){

		if( button ){

			const bool compact = page->width() < 860 ;
			if( compact != button->text().isEmpty() ){

				button->setText( compact ? QString() : text ) ;
			}
		}
	} ;
	new Watch( page,{ QEvent::Resize },fit ) ;
	fit() ;
}

void hideWhenDisabled( QPushButton * w )
{
	auto sync = [ w ](){ w->setVisible( w->isEnabled() ) ; } ;

	new Watch( w,{ QEvent::EnabledChange },sync ) ;

	sync() ;
}

namespace
{
	// The border glows up while the link box has the focus
	class Field : public QFrame
	{
	public:
		Field( QWidget * parent ) : QFrame( parent )
		{
			m_focus = new Ease( this,steady,[ this ](){ this->update() ; } ) ;
			m_hover = new Ease( this,quick,[ this ](){ this->update() ; } ) ;
		}
		void setFocused( bool e )
		{
			m_focus->to( e ) ;
		}
	protected:
		void paintEvent( QPaintEvent * ) override
		{
			const auto& t = tokens() ;

			const qreal fv = m_focus->value() ;
			auto border = blend( blend( t.border,t.muted,0.45 * m_hover->value() ),t.accent,fv ) ;

			QPainter p( this ) ;

			p.setRenderHint( QPainter::Antialiasing ) ;

			const QRectF bounds( this->rect() ) ;

			// Soft warm ambient halo when the hero URL bar is focused
			if( fv > 0.01 ){

				QColor outer = t.accent ;
				outer.setAlphaF( ( t.dark ? 0.14 : 0.10 ) * fv ) ;
				p.setPen( QPen( outer,3.0 ) ) ;
				p.setBrush( Qt::NoBrush ) ;
				p.drawRoundedRect( bounds.adjusted( 1.5,1.5,-1.5,-1.5 ),14.5,14.5 ) ;
			}

			auto width = 1.0 + 0.5 * fv ;
			auto half  = width / 2.0 ;
			const QRectF cardRect = bounds.adjusted( half,half,-half,-half ) ;

			p.setPen( QPen( border,width ) ) ;
			p.setBrush( t.field ) ;
			p.drawRoundedRect( cardRect,14,14 ) ;

			if( t.dark ){

				p.setPen( QPen( QColor( 255,255,255,fv > 0.1 ? 22 : 12 ),1.0 ) ) ;
				p.drawLine( QPointF( cardRect.left() + 14,cardRect.top() + 1.0 ),
					    QPointF( cardRect.right() - 14,cardRect.top() + 1.0 ) ) ;
			}
		}
		bool event( QEvent * e ) override
		{
			if( e->type() == QEvent::Enter || e->type() == QEvent::Leave ){

				m_hover->to( e->type() == QEvent::Enter ) ;
			}

			return QFrame::event( e ) ;
		}
	private:
		Ease * m_focus ;
		Ease * m_hover ;
	} ;
}

QFrame * urlField( QWidget * parent,QLineEdit * url,const QString& placeholder,const QList< QWidget * >& trailing,
		   const std::function< void( const QString& ) >& openInPlaylist )
{
	auto field = new Field( parent ) ;

	auto m = new QHBoxLayout( field ) ;

	auto updateMargins = [ m,field ](){

		if( field->isRightToLeft() ){

			m->setContentsMargins( 6,6,14,6 ) ;
		}else{
			m->setContentsMargins( 14,6,6,6 ) ;
		}
	} ;

	updateMargins() ;

	new Watch( field,{ QEvent::LayoutDirectionChange },updateMargins ) ;
	m->setSpacing( 4 ) ;

	auto link = new QLabel( field ) ;
	auto siteBadge = new QLabel( field ) ;
	siteBadge->setProperty( "modern","accentPill" ) ;
	siteBadge->setSizePolicy( QSizePolicy::Maximum,QSizePolicy::Fixed ) ;
	siteBadge->hide() ;

	QPointer< QLabel > linkPtr( link ) ;
	QPointer< QLabel > siteBadgePtr( siteBadge ) ;
	QPointer< QLineEdit > urlIconPtr( url ) ;

	auto updateIcons = [ linkPtr,urlIconPtr ](){

		if( !linkPtr ){

			return ;
		}

		const bool hasLink = urlIconPtr && !parseWebLink( urlIconPtr->text() ).isEmpty() ;
		linkPtr->setPixmap( pixmap( "link",hasLink ? tokens().accent : tokens().muted,18 ) ) ;
	} ;

	updateIcons() ;

	url->setProperty( "modern","bare" ) ;
	url->setPlaceholderText( placeholder ) ;
	url->setAccessibleName( placeholder ) ;

	m->addWidget( link ) ;
	m->addWidget( siteBadge ) ;
	m->addWidget( url,1 ) ;

	// Shows the link that is on the clipboard, one click puts it in the box
	auto suggest = new QPushButton( field ) ;

	suggest->setProperty( "modern","chip" ) ;
	suggest->setCursor( Qt::PointingHandCursor ) ;
	suggest->setFocusPolicy( Qt::TabFocus ) ;
	suggest->setSizePolicy( QSizePolicy::Maximum,QSizePolicy::Fixed ) ;
	suggest->hide() ;

	m->addWidget( suggest ) ;

	// Offers to switch to the Playlist page when a playlist or channel link is pasted on Download
	QPushButton * playlistChip = nullptr ;

	if( openInPlaylist ){

		playlistChip = new QPushButton( QObject::tr( "Open in Playlist" ),field ) ;
		playlistChip->setProperty( "modern","chip" ) ;
		playlistChip->setCursor( Qt::PointingHandCursor ) ;
		playlistChip->setFocusPolicy( Qt::TabFocus ) ;
		playlistChip->setSizePolicy( QSizePolicy::Maximum,QSizePolicy::Fixed ) ;
		playlistChip->hide() ;

		QObject::connect( playlistChip,&QPushButton::clicked,url,[ url,openInPlaylist ](){

			auto clean = parseWebLink( url->text() ) ;

			if( !clean.isEmpty() ){

				url->clear() ;
				openInPlaylist( clean ) ;
			}
		} ) ;

		m->addWidget( playlistChip ) ;
	}

	auto clear = url->addAction( icon( "x",tokens().muted ),QLineEdit::TrailingPosition ) ;

	clear->setVisible( false ) ;

	QPointer< QAction > clearPtr( clear ) ;

	onThemeChanged( field,[ updateIcons,clearPtr ](){

		updateIcons() ;

		if( clearPtr ){

			clearPtr->setIcon( icon( "x",tokens().muted ) ) ;
		}
	} ) ;

	auto syncClear = [ clear,url ](){

		clear->setToolTip( QObject::tr( "Clear" ) ) ;
		clear->setVisible( !url->text().isEmpty() && url->isEnabled() && !url->isReadOnly() ) ;
	} ;

	QObject::connect( clear,&QAction::triggered,url,[ url ](){

		url->clear() ;
		url->setFocus() ;
	} ) ;

	// A link that was in the box once is not offered again
	auto used = std::make_shared< QString >() ;

	QPointer< QPushButton > suggestPtr( suggest ) ;
	QPointer< QPushButton > playlistChipPtr( playlistChip ) ;
	QPointer< QLineEdit > urlPtr( url ) ;
	QPointer< Field > fieldPtr( field ) ;

	QList< QPointer< QWidget > > trailingPtrs ;

	for( auto * it : trailing ){

		trailingPtrs.append( it ) ;
	}

	auto syncSuggest = [ suggestPtr,playlistChipPtr,siteBadgePtr,urlPtr,fieldPtr,trailingPtrs,used,updateIcons ](){

		if( !suggestPtr || !urlPtr || !fieldPtr ){

			return ;
		}

		updateIcons() ;

		int visibleTrailing = 0 ;

		for( const auto& it : trailingPtrs ){

			if( it && !it->isHidden() ){

				visibleTrailing++ ;
			}
		}

		const int extraWidth = visibleTrailing > 1 ? 140 : 0 ;

		auto current = parseWebLink( urlPtr->text() ) ;

		if( siteBadgePtr ){

			const QString site = !current.isEmpty() ? detectSiteName( current ) : QString() ;
			const bool showSite = !site.isEmpty() && fieldPtr->width() > ( 500 + extraWidth ) ;

			if( showSite && siteBadgePtr->text() != site ){

				siteBadgePtr->setText( site ) ;
			}

			siteBadgePtr->setVisible( showSite ) ;
		}

		if( playlistChipPtr ){

			auto showPl = !current.isEmpty() && parseIsPlaylistLink( current ) && urlPtr->isEnabled() &&
				      fieldPtr->width() > ( 500 + extraWidth ) ;

			playlistChipPtr->setVisible( showPl ) ;
		}

		auto link = urlPtr->text().isEmpty() && urlPtr->isEnabled() ? parseWebLink( QApplication::clipboard()->text() ) : QString() ;

		auto show = !link.isEmpty() && link != *used && fieldPtr->width() > ( 460 + extraWidth ) ;

		if( show ){

			auto shortLink = formatShortUrl( link ) ;
			auto maxW = qBound( 90,fieldPtr->width() - ( 420 + extraWidth ),190 ) ;
			auto text = QObject::tr( "Paste %1" ).arg( suggestPtr->fontMetrics().elidedText( shortLink,Qt::ElideRight,maxW ) ) ;

			suggestPtr->setText( text ) ;
			suggestPtr->setToolTip( link ) ;
			suggestPtr->setAccessibleName( text ) ;
			suggestPtr->setProperty( "link",link ) ;
		}

		if( show && suggestPtr->isHidden() ){

			suggestPtr->show() ;

			reveal( suggestPtr,4,quick ) ;
		}else{
			suggestPtr->setVisible( show ) ;
		}
	} ;

	QObject::connect( suggest,&QPushButton::clicked,url,[ suggest,url ](){

		url->setText( suggest->property( "link" ).toString() ) ;
		url->setFocus() ;
		url->end( false ) ;
	} ) ;

	auto unwrapping = std::make_shared< bool >( false ) ;

	QObject::connect( url,&QLineEdit::textChanged,field,[ url,syncClear,syncSuggest,used,unwrapping ]( const QString& text ){

		if( *unwrapping ){

			return ;
		}

		auto links = parseWebLinks( text ) ;
		auto link  = links.isEmpty() ? parseWebLink( text ) : links.first() ;

		if( !link.isEmpty() ){

			*used = link ;

			// Automatically unwrap single links copied with surrounding quotes or brackets
			if( links.size() <= 1 && link != text.trimmed() ){

				*unwrapping = true ;
				url->setText( link ) ;
				url->end( false ) ;
				*unwrapping = false ;
			}
		}

		syncClear() ;
		syncSuggest() ;
	} ) ;

	QObject::connect( QApplication::clipboard(),&QClipboard::dataChanged,field,syncSuggest ) ;

	new Watch( url,{ QEvent::EnabledChange,QEvent::LanguageChange },[ syncClear,syncSuggest ](){

		syncClear() ;
		syncSuggest() ;
	} ) ;

	new Watch( field,{ QEvent::Show,QEvent::Resize },syncSuggest ) ;

	// Other apps change the clipboard while this one is in the background
	new Watch( url->window(),{ QEvent::WindowActivate },syncSuggest ) ;

	for( auto it : trailing ){

		m->addWidget( it ) ;
	}

	auto focus = [ field,url ](){ field->setFocused( url->hasFocus() ) ; } ;

	new Watch( url,{ QEvent::FocusIn,QEvent::FocusOut },focus ) ;

	showTogether( url,field ) ;

	return field ;
}

namespace
{
	// Same as the presets in the menu, but these work on every website and take the
	// closest available quality instead of failing.
	const char * best  = "-f bestvideo[ext=mp4][vcodec^=av]+bestaudio[ext=m4a]/bestvideo[ext=mp4]+bestaudio[ext=m4a]/bestvideo+bestaudio/best[ext=mp4]/best" ;
	const char * video = "-f bestvideo[height<=%1][ext=mp4][vcodec^=avc]+bestaudio[ext=m4a]/bestvideo[height<=%1]+bestaudio/best[height<=%1]/best" ;
	const char * mp3   = "-f bestaudio/best --extract-audio --audio-quality 0 --audio-format mp3 --embed-thumbnail" ;

	struct Chip
	{
		QPushButton * button ;
		QString options ;
		QString alias ; // unique part of the matching preset
	} ;

	bool matches( const Chip& e,const QString& text )
	{
		return text == e.options || ( !e.alias.isEmpty() && text.contains( e.alias ) ) ;
	}

	struct ManagedOptions
	{
		QString base,from,to ;
		bool subs = false ;
		bool automatic = false ;
	} ;

	ManagedOptions managedOptions( const QString& text )
	{
		// Skip quoted arguments intact, including spaces and flag-like text in output templates.
		static const QRegularExpression flags( QStringLiteral(
			R"re("(?:\\.|[^"\\])*"|'[^']*'|(?:^|\s)(?:--download-sections\s+\*([\d:]+)-([\d:]+)|--(write-subs|embed-subs|write-auto-subs))(?=\s|$))re" ) ) ;

		ManagedOptions result ;
		auto matches = flags.globalMatch( text ) ;
		int pos = 0 ;
		while( matches.hasNext() ){

			const auto match = matches.next() ;
			if( !match.captured( 1 ).isEmpty() ){

				result.from = match.captured( 1 ) ;
				result.to = match.captured( 2 ) ;
			}else if( !match.captured( 3 ).isEmpty() ){

				result.subs = true ;
				result.automatic |= match.captured( 3 ) == "write-auto-subs" ;
			}else{
				continue ;
			}

			result.base += text.mid( pos,match.capturedStart() - pos ) ;
			pos = match.capturedEnd() ;
		}

		result.base += text.mid( pos ) ;
		result.base = result.base.trimmed() ;
		return result ;
	}

	QString appendManagedFlags( const QString& base,const QString& fromNorm,const QString& toNorm,bool subs,bool autoSubs )
	{
		auto out = managedOptions( base ).base ;
		QStringList parts ;

		if( !out.isEmpty() ){

			parts.append( out ) ;
		}

		if( !fromNorm.isEmpty() && !toNorm.isEmpty() ){

			parts.append( QStringLiteral( "--download-sections *%1-%2" ).arg( fromNorm,toNorm ) ) ;
		}

		if( subs ){

			parts.append( QStringLiteral( "--write-subs" ) ) ;
			parts.append( QStringLiteral( "--embed-subs" ) ) ;

			if( autoSubs ){

				parts.append( QStringLiteral( "--write-auto-subs" ) ) ;
			}
		}

		return parts.join( QLatin1Char( ' ' ) ) ;
	}
}

QWidget * formatBar( QWidget * parent,QLineEdit * options,QComboBox * engine,QPushButton * menu,QWidget * advanced )
{
	auto area = new QWidget( parent ) ;
	auto both = new QVBoxLayout( area ) ;

	both->setContentsMargins( 0,0,0,0 ) ;
	both->setSpacing( 0 ) ;

	auto bar = new QWidget( area ) ;
	auto m   = new QHBoxLayout( bar ) ;

	m->setContentsMargins( 0,0,0,0 ) ;
	m->setSpacing( 6 ) ;

	bar->setSizePolicy( QSizePolicy::Preferred,QSizePolicy::Fixed ) ;

	auto clipCard   = card( area ) ;
	auto clipLayout = new QVBoxLayout( clipCard ) ;

	clipLayout->setContentsMargins( 18,14,14,14 ) ;
	clipLayout->setSpacing( 10 ) ;

	auto clipRow   = new QHBoxLayout() ;

	clipRow->setContentsMargins( 0,0,0,0 ) ;
	clipRow->setSpacing( 8 ) ;

	auto clipLabel = new QLabel( QObject::tr( "Clip" ),clipCard ) ;

	clipLabel->setProperty( "modern","caption" ) ;
	clipLabel->setMinimumWidth( 56 ) ;

	auto fromEdit = new QLineEdit( clipCard ) ;

	fromEdit->setPlaceholderText( QStringLiteral( "00:00:00" ) ) ;
	fromEdit->setAccessibleName( QObject::tr( "Start time" ) ) ;
	fromEdit->setMaximumWidth( 116 ) ;
	fromEdit->setLayoutDirection( Qt::LeftToRight ) ;
	fromEdit->setObjectName( "modernClipStart" ) ;

	auto dashLabel = new QLabel( QString::fromUtf8( "\xe2\x80\x93" ),clipCard ) ;

	auto toEdit = new QLineEdit( clipCard ) ;

	toEdit->setPlaceholderText( QStringLiteral( "00:00:00" ) ) ;
	toEdit->setAccessibleName( QObject::tr( "End time" ) ) ;
	toEdit->setMaximumWidth( 116 ) ;
	toEdit->setLayoutDirection( Qt::LeftToRight ) ;
	toEdit->setObjectName( "modernClipEnd" ) ;

	auto clearClip = new QPushButton( QObject::tr( "Clear" ),clipCard ) ;

	setRole( clearClip,Role::Ghost ) ;
	clearClip->hide() ;

	auto clipHint = caption( QString(),clipCard ) ;

	clipHint->hide() ;

	clipRow->addWidget( clipLabel ) ;
	clipRow->addWidget( fromEdit ) ;
	clipRow->addWidget( dashLabel ) ;
	clipRow->addWidget( toEdit ) ;
	clipRow->addWidget( clearClip ) ;
	clipRow->addStretch() ;

	auto subRow       = new QHBoxLayout() ;

	subRow->setContentsMargins( 0,0,0,0 ) ;
	subRow->setSpacing( 14 ) ;

	auto subCheck     = new QCheckBox( QObject::tr( "Subtitles" ),clipCard ) ;
	auto autoSubCheck = new QCheckBox( QObject::tr( "Auto-generated" ),clipCard ) ;

	autoSubCheck->setEnabled( false ) ;

	subRow->addWidget( subCheck ) ;
	subRow->addWidget( autoSubCheck ) ;
	subRow->addStretch() ;

	clipLayout->addLayout( clipRow ) ;
	clipLayout->addWidget( clipHint ) ;
	clipLayout->addLayout( subRow ) ;

	auto clipCol = new Collapsible( clipCard,14,area ) ;
	auto drawer  = new Collapsible( advanced,14,area ) ;

	both->addWidget( bar ) ;
	both->addWidget( clipCol ) ;
	both->addWidget( drawer ) ;
	both->addStretch() ;

	QList< Chip > chips ;

	auto add = [ & ]( const QString& text,const QString& tip,const QString& opts,const QString& alias ){

		auto b = new QPushButton( text,bar ) ;

		b->setProperty( "modern","chip" ) ;
		b->setCheckable( true ) ;
		b->setToolTip( tip ) ;
		b->setCursor( Qt::PointingHandCursor ) ;

		m->addWidget( b ) ;

		chips.append( { b,opts,alias } ) ;
	} ;

	add( QObject::tr( "Auto" ),QObject::tr( "Let the app choose" ),QString(),QString() ) ;
	add( QObject::tr( "Best" ),QObject::tr( "Best video and audio" ),best,QString() ) ;
	add( "1080p",QObject::tr( "Full HD video, or the closest there is" ),QString( video ).arg( 1080 ),"format_note*=1080p" ) ;
	add( "720p",QObject::tr( "HD video, smaller file" ),QString( video ).arg( 720 ),"format_note*=720p" ) ;
	add( "MP3",QObject::tr( "Audio only" ),mp3,"--audio-format mp3" ) ;

	menu->setProperty( "modern","chip" ) ;
	menu->setProperty( "hasMenu",true ) ;
	menu->setCursor( Qt::PointingHandCursor ) ;
	menu->setSizePolicy( QSizePolicy::Fixed,QSizePolicy::Fixed ) ;

	relabel( menu,"Options",QObject::tr( "More" ) ) ;

	m->addWidget( menu ) ;
	m->addStretch() ;

	auto clipText = QObject::tr( "Clip & subs" ) ;
	clipText.replace( QLatin1Char( '&' ),QStringLiteral( "&&" ) ) ;
	auto clipBtn = new QPushButton( clipText,bar ) ;

	setRole( clipBtn,Role::Ghost,"scissors" ) ;

	clipBtn->setObjectName( "modernClipButton" ) ;
	clipBtn->setCheckable( true ) ;
	clipBtn->setSizePolicy( QSizePolicy::Fixed,QSizePolicy::Fixed ) ;

	QObject::connect( clipBtn,&QPushButton::toggled,clipCol,&Collapsible::setOpen ) ;

	m->addWidget( clipBtn ) ;

	auto toggle = new QPushButton( QObject::tr( "Advanced" ),bar ) ;

	setRole( toggle,Role::Ghost,"sliders-horizontal" ) ;

	toggle->setCheckable( true ) ;
	toggle->setSizePolicy( QSizePolicy::Fixed,QSizePolicy::Fixed ) ;

	QObject::connect( toggle,&QPushButton::toggled,drawer,&Collapsible::setOpen ) ;

	m->addWidget( toggle ) ;
	compactAction( parent,toggle ) ;
	compactAction( parent,clipBtn ) ;
	QObject::connect( toggle,&QPushButton::toggled,clipBtn,[ clipBtn ]( bool open ){

		if( open ){

			clipBtn->setChecked( false ) ;
		}
	} ) ;
	QObject::connect( clipBtn,&QPushButton::toggled,toggle,[ toggle ]( bool open ){

		if( open ){

			toggle->setChecked( false ) ;
		}
	} ) ;

	auto busy = std::make_shared< bool >( false ) ;

	auto currentClipRange = [ fromEdit,toEdit,clearClip,clipHint ]( QString& fromOut,QString& toOut ) -> bool {

		const bool hasFrom = !fromEdit->text().trimmed().isEmpty() ;
		const bool hasTo   = !toEdit->text().trimmed().isEmpty() ;

		clearClip->setVisible( hasFrom || hasTo ) ;

		bool fromOk = false ;
		bool toOk   = false ;

		const auto fromNorm = normalizeTimeStamp( fromEdit->text(),&fromOk ) ;
		const auto toNorm   = normalizeTimeStamp( toEdit->text(),&toOk ) ;

		const int fromSec = parseTimeStampSeconds( fromNorm ) ;
		const int toSec   = parseTimeStampSeconds( toNorm ) ;

		if( ( hasFrom && !fromOk ) || ( hasTo && !toOk ) ){

			clipHint->setText( QObject::tr( "Use mm:ss or hh:mm:ss" ) ) ;
			clipHint->show() ;
			return false ;
		}

		if( hasFrom && hasTo && toSec <= fromSec ){

			clipHint->setText( QObject::tr( "End time must be after start time" ) ) ;
			clipHint->show() ;
			return false ;
		}

		clipHint->hide() ;

		if( hasFrom && hasTo && fromSec >= 0 && toSec > fromSec ){

			fromOut = fromNorm ;
			toOut   = toNorm ;
			return true ;
		}

		return false ;
	} ;

	auto sync = [ chips,options,engine,clipBtn,clipCol,clipCard,subCheck,currentClipRange,busy ](){

		*busy = true ;

		auto text  = options->text().trimmed() ;
		auto base  = managedOptions( text ).base ;
		auto ytDlp = engine->currentText().contains( QStringLiteral( "yt-dlp" ),Qt::CaseInsensitive ) ;

		for( const auto& it : chips ){

			it.button->setChecked( matches( it,base ) ) ;
			it.button->setVisible( ytDlp || it.options.isEmpty() ) ;
			it.button->setEnabled( options->isEnabled() ) ;
		}

		clipBtn->setVisible( ytDlp ) ;
		clipBtn->setEnabled( options->isEnabled() ) ;
		clipCard->setEnabled( options->isEnabled() ) ;

		if( !ytDlp && clipCol->isOpen() ){

			clipBtn->setChecked( false ) ;
		}

		QString fromNorm ;
		QString toNorm ;
		const bool hasValidClip = currentClipRange( fromNorm,toNorm ) ;
		const bool hasActive    = hasValidClip || subCheck->isChecked() ;

		if( clipBtn->property( prop::badge ).toBool() != hasActive ){

			clipBtn->setProperty( prop::badge,hasActive ) ;
			clipBtn->update() ;
		}

		*busy = false ;
	} ;

	auto applyModifiers = [ options,subCheck,autoSubCheck,currentClipRange,sync,busy ](){

		autoSubCheck->setEnabled( subCheck->isChecked() ) ;

		if( *busy ){

			return ;
		}

		QString fromNorm ;
		QString toNorm ;

		currentClipRange( fromNorm,toNorm ) ;

		auto next = appendManagedFlags( options->text(),fromNorm,toNorm,
						subCheck->isChecked(),autoSubCheck->isChecked() ) ;

		if( options->text() != next ){

			*busy = true ;
			options->setText( next ) ;
			*busy = false ;
		}
		sync() ;
	} ;

	for( const auto& it : chips ){

		// Not clicked(): screen readers toggle without clicking
		QObject::connect( it.button,&QPushButton::toggled,bar,[ it,options,subCheck,autoSubCheck,currentClipRange,sync,busy ](){

			if( !*busy ){

				QString fromNorm ;
				QString toNorm ;

				currentClipRange( fromNorm,toNorm ) ;

				auto next = appendManagedFlags( it.options,fromNorm,toNorm,
								subCheck->isChecked(),autoSubCheck->isChecked() ) ;

				if( options->text() != next ){

					*busy = true ;
					options->setText( next ) ;
					*busy = false ;
				}
				sync() ;
			}
		} ) ;
	}

	auto normalizeField = []( QLineEdit * ed ){

		bool ok = false ;
		auto norm = normalizeTimeStamp( ed->text(),&ok ) ;

		if( ok && norm != ed->text() ){

			ed->setText( norm ) ;
		}
	} ;

	QObject::connect( fromEdit,&QLineEdit::editingFinished,clipCard,[ fromEdit,normalizeField ](){ normalizeField( fromEdit ) ; } ) ;
	QObject::connect( toEdit,&QLineEdit::editingFinished,clipCard,[ toEdit,normalizeField ](){ normalizeField( toEdit ) ; } ) ;
	QObject::connect( fromEdit,&QLineEdit::textChanged,clipCard,applyModifiers ) ;
	QObject::connect( toEdit,&QLineEdit::textChanged,clipCard,applyModifiers ) ;
	QObject::connect( clearClip,&QPushButton::clicked,clipCard,[ fromEdit,toEdit,applyModifiers ](){

		const QSignalBlocker blockStart( fromEdit ),blockEnd( toEdit ) ;
		fromEdit->clear() ;
		toEdit->clear() ;
		applyModifiers() ;
	} ) ;

	QObject::connect( subCheck,&QCheckBox::toggled,clipCard,applyModifiers ) ;
	QObject::connect( autoSubCheck,&QCheckBox::toggled,clipCard,applyModifiers ) ;

	auto restore = [ options,fromEdit,toEdit,subCheck,autoSubCheck,sync,busy ](){

		if( *busy ){

			return ;
		}

		const auto flags = managedOptions( options->text() ) ;
		*busy = true ;
		fromEdit->setText( flags.from ) ;
		toEdit->setText( flags.to ) ;
		subCheck->setChecked( flags.subs ) ;
		autoSubCheck->setChecked( flags.automatic ) ;
		autoSubCheck->setEnabled( flags.subs ) ;
		*busy = false ;
		sync() ;
	} ;
	QObject::connect( options,&QLineEdit::textChanged,bar,restore ) ;
	QObject::connect( engine,&QComboBox::currentTextChanged,bar,sync ) ;

	new Watch( options,{ QEvent::EnabledChange },sync ) ;

	// The "hide controls" actions also hide the engine box
	new Watch( engine,{ QEvent::ShowToParent,QEvent::HideToParent },[ area,engine ](){

		area->setVisible( !engine->isHidden() ) ;
	} ) ;

	restore() ;

	return area ;
}

QWidget * formRow( QWidget * parent,QWidget * label,const QList< QWidget * >& widgets )
{
	auto row = new QWidget( parent ) ;
	auto m   = new QHBoxLayout( row ) ;

	m->setContentsMargins( 0,0,0,0 ) ;
	m->setSpacing( 6 ) ;

	label->setFixedWidth( 130 ) ;

	auto l = qobject_cast< QLabel * >( label ) ;

	if( l ){

		l->setProperty( "modern","caption" ) ;
		l->setAlignment( Qt::AlignLeading | Qt::AlignVCenter ) ;
		l->setWordWrap( true ) ;
	}

	m->addWidget( label ) ;

	for( int i = 0 ; i < widgets.size() ; i++ ){

		m->addWidget( widgets[ i ],i == 0 ? 1 : 0 ) ;
	}

	return row ;
}

namespace
{
	class EmptyState : public QWidget
	{
	public:
		EmptyState( QTableWidget * t,const QString& iconName,const QString& title,const QString& text ) :
			QWidget( t->viewport() ),m_table( t ),m_iconName( iconName )
		{
			this->setAttribute( Qt::WA_TransparentForMouseEvents ) ;
			this->setObjectName( "modernEmptyState" ) ;

			auto m = new QVBoxLayout( this ) ;

			m->setSpacing( 6 ) ;
			m->addStretch() ;

			m_image = new QLabel( this ) ;
			m_image->setAlignment( Qt::AlignCenter ) ;

			m_title = new QLabel( title,this ) ;
			m_title->setProperty( "modern","section" ) ;
			m_title->setAlignment( Qt::AlignCenter ) ;

			m_text = caption( text,this ) ;
			m_text->setAlignment( Qt::AlignCenter ) ;

			m_filterTitle = new QLabel( t->objectName() == "tableWidgetLibrary" ?
					    QObject::tr( "No matching files" ) : QObject::tr( "No matching downloads" ),this ) ;
			m_filterTitle->setProperty( "modern","section" ) ;
			m_filterTitle->setAlignment( Qt::AlignCenter ) ;
			m_filterTitle->hide() ;

			m_filterText = caption( QObject::tr( "Press Esc to clear the search." ),this ) ;
			m_filterText->setAlignment( Qt::AlignCenter ) ;
			m_filterText->hide() ;

			m->addWidget( m_image ) ;
			m->addSpacing( 6 ) ;
			m->addWidget( m_title ) ;
			m->addWidget( m_text ) ;
			m->addWidget( m_filterTitle ) ;
			m->addWidget( m_filterText ) ;
			m->addStretch() ;

			this->updateIcon() ;

			onThemeChanged( this,[ this ](){ this->updateIcon() ; } ) ;

			QPointer< EmptyState > self( this ) ;
			auto sync = [ self ](){

				if( self ){

					self->sync() ;
				}
			} ;

			QObject::connect( t->model(),&QAbstractItemModel::rowsInserted,this,sync ) ;
			QObject::connect( t->model(),&QAbstractItemModel::rowsRemoved,this,sync ) ;
			QObject::connect( t->model(),&QAbstractItemModel::modelReset,this,sync ) ;

			new Watch( t->viewport(),{ QEvent::Resize },sync ) ;

			this->sync() ;
		}
		void sync()
		{
			const int total = m_table->rowCount() ;
			const bool empty = total == m_table->verticalHeader()->hiddenSectionCount() ;
			const bool filtered = total > 0 && empty ;

			if( filtered != m_filtered ){

				m_filtered = filtered ;
				this->updateIcon() ;
			}

			m_title->setVisible( !filtered ) ;
			m_text->setVisible( !filtered ) ;
			m_filterTitle->setVisible( filtered ) ;
			m_filterText->setVisible( filtered ) ;

			this->setGeometry( m_table->viewport()->rect() ) ;

			if( empty && this->isHidden() ){

				this->show() ;

				reveal( this ) ;
			}else{
				this->setVisible( empty ) ;
			}
		}
	private:
		void updateIcon()
		{
			m_image->setPixmap( pixmap( m_filtered ? "search" : m_iconName,tokens().muted,40 ) ) ;
		}
		QTableWidget * m_table ;
		QString m_iconName ;
		QLabel * m_image ;
		QLabel * m_title ;
		QLabel * m_text ;
		QLabel * m_filterTitle ;
		QLabel * m_filterText ;
		bool m_filtered = false ;
	} ;

	QHash< QTableWidget *,QPointer< QWidget > >& emptyStates()
	{
		static QHash< QTableWidget *,QPointer< QWidget > > map ;

		return map ;
	}
}

void emptyState( QTableWidget * t,const QString& iconName,const QString& title,const QString& text )
{
	if( !t ){

		return ;
	}

	auto w = new EmptyState( t,iconName,title,text ) ;

	emptyStates().insert( t,w ) ;

	QObject::connect( t,&QObject::destroyed,[ t ](){

		emptyStates().remove( t ) ;
	} ) ;
}

void refreshEmptyState( QTableWidget * t )
{
	if( !t ){

		return ;
	}

	if( auto w = emptyStates().value( t ) ){

		static_cast< EmptyState * >( w.data() )->sync() ;
	}
}
}
