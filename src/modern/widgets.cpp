/*
 *  Media Downloader Modern: presentation layer on top of Media Downloader.
 *  Licensed under GPLv2+, same as the rest of the project.
 */

#include "theme.h"
#include "widgets.h"
#include "motion.h"

#include <QAbstractItemModel>
#include <QApplication>
#include <QClipboard>
#include <QPainter>
#include <QPointer>
#include <QTimer>
#include <QUrl>

#include <memory>

namespace modern
{
std::function< void() > later( QObject * parent,int ms,std::function< void() > f )
{
	auto timer = new QTimer( parent ) ;

	timer->setSingleShot( true ) ;
	timer->setInterval( ms ) ;

	QObject::connect( timer,&QTimer::timeout,parent,std::move( f ) ) ;

	return [ timer ](){

		if( !timer->isActive() ){

			timer->start() ;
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

			auto border = blend( blend( t.border,t.muted,0.45 * m_hover->value() ),t.accent,m_focus->value() ) ;

			QPainter p( this ) ;

			p.setRenderHint( QPainter::Antialiasing ) ;

			auto width = 1 + 0.5 * m_focus->value() ;
			auto half  = width / 2 ;

			p.setPen( QPen( border,width ) ) ;
			p.setBrush( t.field ) ;
			p.drawRoundedRect( QRectF( this->rect() ).adjusted( half,half,-half,-half ),14,14 ) ;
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

	m->setContentsMargins( 14,6,6,6 ) ;
	m->setSpacing( 4 ) ;

	auto link = new QLabel( field ) ;

	auto updateIcons = [ link ](){

		link->setPixmap( pixmap( "link",tokens().muted,18 ) ) ;
	} ;

	updateIcons() ;

	url->setProperty( "modern","bare" ) ;
	url->setPlaceholderText( placeholder ) ;
	url->setAccessibleName( placeholder ) ;

	m->addWidget( link ) ;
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

			auto clean = webLink( url->text() ) ;

			if( !clean.isEmpty() ){

				url->clear() ;
				openInPlaylist( clean ) ;
			}
		} ) ;

		m->addWidget( playlistChip ) ;
	}

	auto clear = url->addAction( icon( "x",tokens().muted ),QLineEdit::TrailingPosition ) ;

	clear->setVisible( false ) ;

	onThemeChanged( field,[ updateIcons,clear ](){

		updateIcons() ;
		clear->setIcon( icon( "x",tokens().muted ) ) ;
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

	auto syncSuggest = [ suggestPtr,playlistChipPtr,urlPtr,fieldPtr,used ](){

		if( !suggestPtr || !urlPtr || !fieldPtr ){

			return ;
		}

		auto current = webLink( urlPtr->text() ) ;

		if( playlistChipPtr ){

			auto showPl = !current.isEmpty() && isPlaylistLink( current ) && urlPtr->isEnabled() && fieldPtr->width() > 500 ;

			playlistChipPtr->setVisible( showPl ) ;
		}

		auto link = urlPtr->text().isEmpty() && urlPtr->isEnabled() ? webLink( QApplication::clipboard()->text() ) : QString() ;

		auto show = !link.isEmpty() && link != *used && fieldPtr->width() > 460 ;

		if( show ){

			QUrl u( link ) ;

			auto host = u.host() ;

			if( host.startsWith( QStringLiteral( "www." ),Qt::CaseInsensitive ) ){

				host.remove( 0,4 ) ;
			}

			auto shortLink = host + u.path() ;

			if( u.hasQuery() ){

				shortLink += "?" + u.query() ;
			}

			auto maxW = qBound( 90,fieldPtr->width() - 420,190 ) ;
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

		auto link = webLink( text ) ;

		if( !link.isEmpty() ){

			*used = link ;

			// Automatically unwrap links copied with surrounding quotes or brackets
			if( link != text.trimmed() ){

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

	auto drawer = new Collapsible( advanced,14,area ) ;

	both->addWidget( bar ) ;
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

	auto busy = std::make_shared< bool >( false ) ;

	auto sync = [ chips,options,engine,busy ](){

		*busy = true ;

		auto text  = options->text().trimmed() ;
		auto ytDlp = engine->currentText().contains( "yt-dlp" ) ;

		for( const auto& it : chips ){

			it.button->setChecked( matches( it,text ) ) ;
			it.button->setVisible( ytDlp || it.options.isEmpty() ) ;
			it.button->setEnabled( options->isEnabled() ) ;
		}

		*busy = false ;
	} ;

	for( const auto& it : chips ){

		// Not clicked(): screen readers toggle without clicking
		QObject::connect( it.button,&QPushButton::toggled,bar,[ it,options,sync,busy ](){

			if( !*busy ){

				if( options->text() != it.options ){

					options->setText( it.options ) ;
				}else{
					sync() ;
				}
			}
		} ) ;
	}

	QObject::connect( options,&QLineEdit::textChanged,bar,sync ) ;
	QObject::connect( engine,&QComboBox::currentTextChanged,bar,sync ) ;

	new Watch( options,{ QEvent::EnabledChange },sync ) ;

	menu->setProperty( "modern","chip" ) ;
	menu->setProperty( "hasMenu",true ) ;
	menu->setCursor( Qt::PointingHandCursor ) ;
	menu->setSizePolicy( QSizePolicy::Fixed,QSizePolicy::Fixed ) ;

	relabel( menu,"Options",QObject::tr( "More" ) ) ;

	m->addWidget( menu ) ;
	m->addStretch() ;

	auto toggle = new QPushButton( QObject::tr( "Advanced" ),bar ) ;

	setRole( toggle,Role::Ghost,"sliders-horizontal" ) ;

	toggle->setCheckable( true ) ;
	toggle->setSizePolicy( QSizePolicy::Fixed,QSizePolicy::Fixed ) ;

	QObject::connect( toggle,&QPushButton::toggled,drawer,&Collapsible::setOpen ) ;

	// The "hide controls" actions also hide the engine box
	new Watch( engine,{ QEvent::ShowToParent,QEvent::HideToParent },[ area,engine ](){

		area->setVisible( !engine->isHidden() ) ;
	} ) ;

	m->addWidget( toggle ) ;

	sync() ;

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
			this->setObjectName( "modernEmptyState" ) ;
			this->setAttribute( Qt::WA_TransparentForMouseEvents ) ;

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

			m_filterTitle = new QLabel( QObject::tr( "No matching files" ),this ) ;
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
			auto total = m_table->rowCount() ;
			int shown = 0 ;

			for( int i = 0 ; i < total ; i++ ){

				if( !m_table->isRowHidden( i ) ){

					shown++ ;
					break ;
				}
			}

			auto empty = shown == 0 ;
			auto filtered = total > 0 && shown == 0 ;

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
}

void emptyState( QTableWidget * t,const QString& iconName,const QString& title,const QString& text )
{
	new EmptyState( t,iconName,title,text ) ;
}

void refreshEmptyState( QTableWidget * t )
{
	if( !t ){

		return ;
	}

	if( auto w = t->viewport()->findChild< QWidget * >( "modernEmptyState",Qt::FindDirectChildrenOnly ) ){

		static_cast< EmptyState * >( w )->sync() ;
	}
}
}
